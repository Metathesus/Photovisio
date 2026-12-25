// Photovisio Linux — GPL-3.0
#pragma once
#include "Player.h"

class Controls final : public QFrame {
    Player *player;
    QTimer poll;
    QToolButton *play, *speaker;
    QLabel *time = new QLabel;
    QSlider *position = new QSlider(Qt::Horizontal);
    QSlider *level = new QSlider(Qt::Horizontal);
    static QString clockText(int seconds) {
        return QString("%1:%2").arg(seconds/60).arg(seconds%60,2,10,QChar('0'));
    }
public:
#ifdef PV_SMOKE
    bool hasTime() const { return time->text().contains('/'); }
#endif
    QToolButton *prev, *next, *slides, *rotate, *stats, *exit, *options, *monitor;
    QLabel *name = new QLabel;
    explicit Controls(QStackedWidget *parent,Player *p):QFrame(parent),player(p) {
        setObjectName("controls");
        setStyleSheet("#controls,#controls QWidget{background:#1b1e23;color:#f6f7fa;}"
                      "#controls QToolButton{border:none;border-radius:4px;padding:4px;}"
                      "#controls QToolButton:hover{background:#404955;}"
                      "#controls QToolButton:checked{background:#126fc2;}"
                      "#controls QSlider::groove:horizontal{height:4px;background:#495564;}"
                      "#controls QSlider::sub-page:horizontal{background:#369ae6;}"
                      "#controls QSlider::handle:horizontal{background:#ecf4ff;width:10px;margin:-4px 0;border-radius:5px;}");
        auto layout=new QHBoxLayout(this);
        layout->setContentsMargins(10,4,10,4);
        layout->setSpacing(6);
        auto button=[&](QString label,QString tip,QIcon icon={}) {
            auto b=new QToolButton;
            b->setFocusPolicy(Qt::NoFocus);
            b->setFixedSize(34,32);
            b->setIconSize({20,20});
            if (icon.isNull()) b->setText(label); else b->setIcon(icon);
            b->setToolTip(tip);
            layout->addWidget(b);
            return b;
        };
        auto icon=[&](QStyle::StandardPixmap id){return style()->standardIcon(id);};
        prev=button("◀","Précédent · ←");
        next=button("▶","Suivant · Espace");
        QPixmap screen(40,40);
        screen.fill(Qt::transparent);
        QPainter pen(&screen);
        pen.setPen(QPen(Qt::white,3));
        pen.drawRect(4,5,32,22);
        pen.drawLine(20,27,20,35);
        pen.drawLine(11,35,29,35);
        pen.end();
        slides=button({},"Diaporama · S   |   Clic droit pour la durée",QIcon(screen));
        slides->setCheckable(true);
        slides->setContextMenuPolicy(Qt::CustomContextMenu);
        rotate=button("↻","Rotation à droite · R");
        play=button("Ⅱ","Lecture / pause");
        name->setTextFormat(Qt::PlainText);
        name->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
        layout->addWidget(name,2);
        position->setRange(0,1000);
        position->setFocusPolicy(Qt::NoFocus);
        layout->addWidget(position,4);
        layout->addWidget(time);
        speaker=button({},"Couper / rétablir le son",icon(QStyle::SP_MediaVolume));
        level->setRange(0,100);
        level->setFixedWidth(76);
        level->setFocusPolicy(Qt::NoFocus);
        layout->addWidget(level);
        stats=button("F2","Statistiques vidéo");
        monitor=button("▣","Écran suivant · Ctrl+M");
        monitor->setVisible(QGuiApplication::screens().size()>1);
        options=button("⚙","Paramètres");
        exit=button("✕","Retour à l’explorateur · Échap");
        connect(play,&QToolButton::clicked,p,&Player::pause);
        connect(stats,&QToolButton::clicked,p,&Player::toggleStats);
        connect(speaker,&QToolButton::clicked,p,&Player::mute);
        connect(level,&QSlider::valueChanged,p,&Player::volume);
        connect(position,&QSlider::sliderReleased,this,[this]{player->seek(position->value());});
        connect(position,&QSlider::actionTriggered,this,[this](int action){
            if (action!=QAbstractSlider::SliderMove && !position->isSliderDown()) player->seek(position->sliderPosition());
        });
        connect(&poll,&QTimer::timeout,p,&Player::pollControls);
        p->controls=[this](double pos,double duration,bool paused,int vol,bool muted) {
            if (!position->isSliderDown()) position->setValue(duration>0?qRound(1000*pos/duration):0);
            time->setText(clockText(int(pos))+" / "+clockText(int(duration)));
            QSignalBlocker block(level);
            if (!level->isSliderDown()) level->setValue(vol);
            play->setText(paused?"▶":"Ⅱ");
            speaker->setIcon(style()->standardIcon(muted?QStyle::SP_MediaVolumeMuted:QStyle::SP_MediaVolume));
        };
        hide();
    }
    void media(QString file,bool movie) {
        name->setText(file);
        name->setToolTip(file);
        rotate->setVisible(!movie);
        for (QWidget *w:QList<QWidget*>{play,position,time,speaker,level,stats}) w->setVisible(movie);
        time->clear();
        position->setValue(0);
        if (movie && isVisible()) poll.start(400); else poll.stop();
        raise();
    }
    void reveal() {
        setGeometry(0,parentWidget()->height()-42,parentWidget()->width(),42);
        raise();
        show();
        if (play->isVisible()) {player->pollControls();poll.start(400);}
    }
    void hideEvent(QHideEvent *e) override {poll.stop();QFrame::hideEvent(e);}
};
