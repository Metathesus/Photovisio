// Photovisio Linux — GPL-3.0
#pragma once
#include <QLabel>
#include <QTimer>
#include <QLocale>
#include <mpv/client.h>

struct PlaybackOptions {
    QString decoder = "auto-safe";
    bool light = true;
    static QString label(const QString &mode) {
        if (mode=="auto-safe") return "Automatique";
        if (mode=="vaapi") return "VA-API";
        if (mode=="vaapi-copy") return "VA-API Copy";
        if (mode=="no") return "Logiciel";
        return mode;
    }
};

// One asynchronous snapshot per second, only when F2 is enabled.
class VideoStats : public QLabel {
    quint64 generation = 1;
    QString glRenderer;

    static QString number(const QString &raw, int decimals, double divisor=1) {
        bool ok=false;
        double value=raw.toDouble(&ok);
        return ok ? QLocale(QLocale::French).toString(value/divisor,'f',decimals) : "—";
    }
    static QString pixelDescription(QString pixel) {
        if (pixel.isEmpty()) return "—";
        if (pixel=="yuv420p" || pixel=="yuvj420p" || pixel=="nv12" || pixel=="yuv422p" || pixel=="yuv444p")
            return pixel + " · 8 bits";
        if (pixel.contains("p10") || pixel.startsWith("p010")) return pixel + " · 10 bits";
        if (pixel.contains("p12") || pixel.startsWith("p012")) return pixel + " · 12 bits";
        return pixel;
    }
public:
    QTimer refresh;
    explicit VideoStats(QWidget *parent) : QLabel(parent) {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setTextFormat(Qt::PlainText);
        setStyleSheet("background:rgba(15,18,22,225);color:#f4f6fa;padding:14px;border-radius:6px;font-size:14px;");
        move(16,68);
        hide();
        refresh.setInterval(1000);
    }
    void reset() {
        ++generation;
        hide();
        setText({});
    }
    void setRenderer(QString value) { glRenderer=value; }
    void request(mpv_handle *ctx,decltype(&mpv_command_async) command) {
        const char *args[] = {"expand-text",
            "${=hwdec-current:}|${=video-format:}|${=width:}|${=height:}|${=container-fps:}|"
            "${=video-params/hw-pixelformat:}|${=video-params/pixelformat:}|${=video-bitrate:}|"
            "${=decoder-frame-drop-count:}|${=frame-drop-count:}|${=paused-for-cache:}|"
            "${=current-tracks/video/demux-bitrate:}|${=file-size:}|${=duration:}",nullptr};
        command(ctx,generation,args);
    }
    void handle(const mpv_event &event,const PlaybackOptions &options) {
        if (!refresh.isActive() || event.reply_userdata!=generation || event.error<0 || !event.data) return;
        auto &result = static_cast<mpv_event_command*>(event.data)->result;
        if (result.format!=MPV_FORMAT_STRING) return;
        auto fields = QString::fromUtf8(result.u.string).split('|');
        if (fields.size()!=14) return;
        auto hw = fields[0];
        auto actual = hw.isEmpty() ? QString("Indéterminé") : PlaybackOptions::label(hw);
        if (hw=="no" && options.decoder!="no") actual += " · sans accélération";
        auto pixel = pixelDescription(fields[5].isEmpty() ? fields[6] : fields[5]);
        QString bitrate = "Débit indisponible";
        if (fields[7].toDouble()>0)
            bitrate = number(fields[7],2,1000000)+" Mbit/s";
        else if (fields[11].toDouble()>0)
            bitrate = number(fields[11],2,1000000)+" Mbit/s (piste)";
        else if (fields[12].toDouble()>0 && fields[13].toDouble()>0)
            bitrate = number(fields[12],2,125000*fields[13].toDouble())+" Mbit/s (fichier entier)";
        auto name = fields[1]=="hevc" ? QString("H.265") : fields[1]=="h264" ? QString("H.264") : fields[1];
        QStringList lines{
            "VIDÉO     ·     F2 pour masquer",
            QString("%1 × %2    ·    %3 i/s    ·    %4").arg(fields[2],fields[3],number(fields[4],2),name),
            QString("%1    ·    %2").arg(pixel,bitrate),
            "",
            "Mode demandé     " + PlaybackOptions::label(options.decoder),
            "Décodage actif     " + actual,
            QString("Rendu     %1 · %2").arg(options.light ? "Léger" : "Standard",glRenderer.left(48)),
            "",
            QString("Images perdues     décodage %1    ·    affichage %2")
                .arg(number(fields[8],0),number(fields[9],0))
        };
        if (fields[10]=="yes") lines << "Lecture suspendue · remplissage du tampon";
        auto value = lines.join('\n');
        if (value!=text()) {
            setText(value);
            adjustSize();
            show();
        }
    }
};
