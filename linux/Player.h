// Photovisio Linux — GPL-3.0
#pragma once
#include <QOpenGLWidget>
#include <QOpenGLFunctions>
#include <QLabel>
#include <QLibrary>
#include <vector>
#include <functional>
#include <mpv/client.h>
#include <mpv/render_gl.h>
#include <QGuiApplication>
#include "VideoStats.h"

// Only use the render API. mpv never creates a window or handles input.
class Player final : public QOpenGLWidget {
    QLibrary modern{"libmpv.so.2"}, legacy{"libmpv.so.1"};
    mpv_handle *ctx = nullptr;
    mpv_render_context *render = nullptr;
    QLabel *notice = new QLabel(this);
    VideoStats *stats = new VideoStats(this);
    PlaybackOptions options;
    QLibrary wayland{"libwayland-client.so.0"};
    struct wl_display;
    wl_display *wl = nullptr;
    void (*closeDisplay)(wl_display*) = nullptr;
    bool active = false;
    bool ended = false;
    bool loaded = false;
    int frames = 0;

    // The same package runs with the two versions of the client ABI.
    struct Api {
        decltype(&mpv_create) create;
        decltype(&mpv_initialize) init;
        decltype(&mpv_set_option_string) option;
        decltype(&mpv_terminate_destroy) destroy;
        decltype(&mpv_command_async) command;
        decltype(&mpv_wait_event) wait;
        decltype(&mpv_set_wakeup_callback) wake;
        decltype(&mpv_observe_property) observe;
        decltype(&mpv_render_context_create) setup;
        decltype(&mpv_render_context_render) paint;
        decltype(&mpv_render_context_set_update_callback) onUpdate;
        decltype(&mpv_render_context_update) update;
        decltype(&mpv_render_context_free) release;
        bool bind(QLibrary &lib) {
            auto resolve = [&lib](auto &fn, const char *name) {
                fn = reinterpret_cast<std::decay_t<decltype(fn)>>(lib.resolve(name));
                return fn != nullptr;
            };
            return resolve(create,"mpv_create") && resolve(init,"mpv_initialize")
                && resolve(option,"mpv_set_option_string") && resolve(destroy,"mpv_terminate_destroy")
                && resolve(command,"mpv_command_async") && resolve(wait,"mpv_wait_event")
                && resolve(wake,"mpv_set_wakeup_callback") && resolve(observe,"mpv_observe_property")
                && resolve(setup,"mpv_render_context_create") && resolve(paint,"mpv_render_context_render")
                && resolve(onUpdate,"mpv_render_context_set_update_callback")
                && resolve(update,"mpv_render_context_update") && resolve(release,"mpv_render_context_free");
        }
    } api{};

    // Let libmpv import decoded frames using the desktop's native display.
    // Qt 6.2 lacks a public Wayland display accessor, so own a connection
    // for VA-API and keep it alive as long as the render context.
    mpv_render_param displayParam() {
        if (options.decoder=="no" || options.decoder=="vaapi-copy") return {};
#if QT_CONFIG(xcb)
        if (auto *x11 = qGuiApp->nativeInterface<QNativeInterface::QX11Application>())
            return {MPV_RENDER_PARAM_X11_DISPLAY,x11->display()};
#endif
        if (QGuiApplication::platformName().startsWith("wayland")) {
            auto openDisplay = reinterpret_cast<wl_display*(*)(const char*)>(wayland.resolve("wl_display_connect"));
            closeDisplay = reinterpret_cast<decltype(closeDisplay)>(wayland.resolve("wl_display_disconnect"));
            if (openDisplay && closeDisplay) wl = openDisplay(nullptr);
            if (wl) return {MPV_RENDER_PARAM_WL_DISPLAY,wl};
        }
        return {};
    }
    void refreshStats() {
        if (ctx && active && loaded && stats->refresh.isActive()) stats->request(ctx,api.command);
    }
    void message(const QString &text) {
        notice->setText(text);
        notice->adjustSize();
        notice->setVisible(!text.isEmpty());
    }
    void events() {
        while (ctx) {
            const auto *event = api.wait(ctx,0);
            if (event->event_id == MPV_EVENT_NONE) break;
            if (!active) continue;
            if (event->event_id == MPV_EVENT_COMMAND_REPLY) {
                if (event->reply_userdata==controlId && event->error>=0 && event->data && controls) {
                    auto &result=static_cast<mpv_event_command*>(event->data)->result;
                    if (result.format==MPV_FORMAT_STRING) {
                        auto parts=QString::fromUtf8(result.u.string).split('|');
                        if (parts.size()==5) controls(parts[0].toDouble(),parts[1].toDouble(),
                            parts[2]=="yes",qRound(parts[3].toDouble()),parts[4]=="yes");
                    }
                } else stats->handle(*event,options);
            } else if (event->event_id == MPV_EVENT_START_FILE) {
                stats->reset();
                ended = loaded = false;
                frames = 0;
                message({});
            } else if (event->event_id == MPV_EVENT_FILE_LOADED) {
                loaded = true;
                refreshStats();
            } else if (event->event_id == MPV_EVENT_PLAYBACK_RESTART) {
                refreshStats();
                pollControls();
            } else if (event->event_id == MPV_EVENT_END_FILE) {
                loaded = false;
                stats->reset();
                auto *end = static_cast<mpv_event_end_file*>(event->data);
                if (end && end->reason == MPV_END_FILE_REASON_ERROR) {
                    message("Lecture impossible · vérifiez le fichier");
                    if (onError) onError();
                }
            } else if (event->event_id == MPV_EVENT_PROPERTY_CHANGE && loaded) {
                const auto *prop = static_cast<mpv_event_property*>(event->data);
                if (prop->format != MPV_FORMAT_FLAG) continue;
                ended = *static_cast<int*>(prop->data);
                if (ended) {
                    refreshStats();
                    if (onEnd) onEnd();
                }
                message(ended ? "↻  Fin de la vidéo · cliquer pour relire" : "");
            }
        }
    }
    void cleanup() {
        if (!ctx) return;
        api.wake(ctx,nullptr,nullptr);
        if (render) {
            makeCurrent();
            api.onUpdate(render,nullptr,nullptr);
            api.release(render);
            render = nullptr;
            doneCurrent();
        }
        api.destroy(ctx);
        ctx = nullptr;
        if (wl) {
            closeDisplay(wl);
            wl = nullptr;
        }
    }
    bool start() {
        if (render) return true;
        if (!isValid() || !api.bind(modern.load() ? modern : legacy)) return false;
        ctx = api.create();
        if (!ctx) return false;
        api.option(ctx,"config","no");
        auto cache=QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation);
        if (!cache.isEmpty()) {
            auto dir=cache+"/Photovisio/mpv-cache";
            if (QDir().mkpath(dir) && api.option(ctx,"gpu-shader-cache-dir",dir.toUtf8().constData())<0)
                api.option(ctx,"cache-dir",dir.toUtf8().constData());
        }
        if (api.option(ctx,"hwdec",options.decoder.toUtf8().constData())<0)
            qWarning()<<"Mode de décodage indisponible"<<options.decoder;
        // Qt presents frames asynchronously (BLOCK_FOR_TARGET_TIME is off).
        api.option(ctx,"video-timing-offset","0");
        if (options.light) {
            for (auto key : {"scale","cscale","dscale"}) api.option(ctx,key,"bilinear");
            for (auto key : {"correct-downscaling","linear-downscaling","deband","interpolation"})
                api.option(ctx,key,"no");
            api.option(ctx,"fbo-format","rgba8");
        }
        api.option(ctx,"keep-open","yes");
        api.option(ctx,"audio-display","no");
        if (api.option(ctx,"vo","libmpv") < 0 || api.init(ctx)<0) {
            cleanup();
            return false;
        }
        makeCurrent();
        auto renderer = context()->functions()->glGetString(GL_RENDERER);
        stats->setRenderer(QString::fromUtf8(reinterpret_cast<const char*>(renderer)));
        mpv_opengl_init_params gl{};
        gl.get_proc_address = [](void *, const char *name) {
            return reinterpret_cast<void*>(QOpenGLContext::currentContext()->getProcAddress(name));
        };
        mpv_render_param params[] = {
            {MPV_RENDER_PARAM_API_TYPE, const_cast<char*>(MPV_RENDER_API_TYPE_OPENGL)},
            {MPV_RENDER_PARAM_OPENGL_INIT_PARAMS, &gl}, displayParam(), {}
        };
        int result = api.setup(&render,ctx,params);
        doneCurrent();
        if (result<0) {
            render = nullptr;
            cleanup();
            return false;
        }
        api.wake(ctx,[](void *data) {
            auto self = static_cast<Player*>(data);
            QMetaObject::invokeMethod(self,&Player::events,Qt::QueuedConnection);
        },this);
        api.observe(ctx,1,"eof-reached",MPV_FORMAT_FLAG);
        api.onUpdate(render,[](void *data) {
            auto self = static_cast<Player*>(data);
            QMetaObject::invokeMethod(self,[self]{self->update();},Qt::QueuedConnection);
        },this);
        return true;
    }
    void initializeGL() override {
        connect(context(),&QOpenGLContext::aboutToBeDestroyed,this,&Player::cleanup,Qt::DirectConnection);
    }
    void paintGL() override {
        if (!render || !active) {
            context()->functions()->glClear(GL_COLOR_BUFFER_BIT);
            return;
        }
        auto sizePx = size()*devicePixelRatioF();
        mpv_opengl_fbo target{int(defaultFramebufferObject()),sizePx.width(),sizePx.height(),0};
        int flip = 1, block = 0;
        mpv_render_param params[] = {
            {MPV_RENDER_PARAM_OPENGL_FBO,&target}, {MPV_RENDER_PARAM_FLIP_Y,&flip},
            {MPV_RENDER_PARAM_BLOCK_FOR_TARGET_TIME,&block}, {}
        };
        auto flags = api.update(render);
        if (api.paint(render,params)>=0 && (flags & MPV_RENDER_UPDATE_FRAME)) ++frames;
    }
    bool send(std::initializer_list<const char*> args) {
        std::vector<const char*> command(args);
        return api.command(ctx,0,command.data()) >= 0;
    }
public:
    static constexpr uint64_t controlId=0x50560001;
    std::function<void(double,double,bool,int,bool)> controls;
    std::function<void()> onEnd,onError;
    bool atEnd() const { return ended; }
    void pollControls() {
        if (!ctx || !active || !loaded) return;
        const char *args[]={"expand-text","${=time-pos:}|${=duration:}|${=pause:}|${=volume:}|${=mute:}",nullptr};
        api.command(ctx,controlId,args);
    }
    void seek(int thousandths) {
        auto percent=QByteArray::number(thousandths/10.0);
        if (active) send({"seek",percent.constData(),"absolute-percent",nullptr});
    }
    void volume(int value) {
        auto level=QByteArray::number(value);
        if (active) send({"set","volume",level.constData(),nullptr});
    }
    void cycleTrack(bool subtitles) { if (active) send({"cycle",subtitles?"sid":"aid",nullptr}); }
    void mute() { if (active) send({"cycle","mute",nullptr}); }
    Player() {
        connect(&stats->refresh,&QTimer::timeout,this,&Player::refreshStats);
        notice->setAttribute(Qt::WA_TransparentForMouseEvents);
        notice->setStyleSheet("background:#24272b;color:white;padding:8px;");
        notice->move(16,16);
        notice->hide();
    }
    ~Player() override {
        if (context()) disconnect(context(),nullptr,this,nullptr);
        cleanup();
    }
    void toggleStats() {
        if (stats->refresh.isActive()) {
            stats->refresh.stop();
            stats->reset();
        } else {
            stats->refresh.start();
            refreshStats();
        }
    }
    bool play(const QString &path, const PlaybackOptions &requested) {
        if (requested.decoder!=options.decoder || requested.light!=options.light) {
            cleanup();
            options=requested;
        }
        stats->reset();
        if (!start()) return false;
        message({});
        ended = loaded = false;
        frames = 0;
        const auto bytes = path.toUtf8();
        active = send({"loadfile",bytes.constData(),"replace",nullptr});
        if (active) send({"set","pause","no",nullptr});
        return active;
    }
    void stop() {
        if (active) send({"stop",nullptr});
        active = ended = loaded = false;
        stats->refresh.stop();
        stats->reset();
        notice->hide();
    }
    void pause() {
        if (!active) return;
        if (ended) {
            send({"seek","0","absolute+exact",nullptr});
            send({"set","pause","no",nullptr});
        } else send({"cycle","pause",nullptr});
    }
#ifdef PV_SMOKE
    QString statsText() const { return stats->isVisible() ? stats->text() : QString(); }
    bool finished() const { return loaded && ended && frames>1; }
    bool playing() const { return loaded && !ended && frames>1; }
#endif
};
