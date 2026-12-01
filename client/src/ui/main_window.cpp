#include "main_window.h"
#include "app/call_controller.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QGroupBox>
#include <QGraphicsDropShadowEffect>
#include <QUuid>
#include <QTimer>
#include <QScrollArea>
#include <QFrame>
#include <QSizePolicy>
#include <QHostInfo>
#include <QRandomGenerator>
#include <QStyle>

namespace lighicall {

namespace {
QString random_uid() {
    const quint32 n = QRandomGenerator::global()->bounded(1000, 9999);
    return QString("user-%1").arg(n);
}
} // namespace

MainWindow::MainWindow(CallController* controller, QWidget* parent)
    : QMainWindow(parent)
    , controller_(controller)
{
    setWindowTitle("LighiCall");
    resize(420, 720);
    setMinimumSize(360, 600);

    apply_dark_theme();

    stack_ = new QStackedWidget(this);
    setCentralWidget(stack_);

    build_home_page();
    build_settings_page();
    stack_->addWidget(home_page_);
    stack_->addWidget(settings_page_);
    stack_->setCurrentWidget(home_page_);

    connect(controller_, &CallController::status_changed, this, &MainWindow::on_status);
    connect(controller_, &CallController::stats_updated,  this, &MainWindow::on_stats);

    // Peer list refresh
    auto* t = new QTimer(this);
    connect(t, &QTimer::timeout, this, &MainWindow::on_refresh_peers);
    t->start(1000);

    // Defaults: auto uid/name from host
    const QString host = QHostInfo::localHostName();
    uid_edit_->setText(random_uid());
    name_edit_->setText(host.isEmpty() ? QStringLiteral("Guest") : host);
}

void MainWindow::apply_dark_theme() {
    setStyleSheet(R"(
        QMainWindow, QWidget {
            background-color: #121212;
            color: #e8e8e8;
            font-family: "Segoe UI", "Ubuntu", sans-serif;
            font-size: 13px;
        }
        QLabel#titleLabel {
            font-size: 18px;
            font-weight: 600;
            color: #f0f0f0;
        }
        QLabel#mutedLabel {
            color: #8a8a8a;
            font-size: 12px;
        }
        QLabel#badge {
            background-color: #2a2a2a;
            color: #a0a0a0;
            border-radius: 11px;
            padding: 4px 10px;
            font-size: 11px;
        }
        QLabel#badgeOn {
            background-color: #1e3a2f;
            color: #6ddea8;
            border-radius: 11px;
            padding: 4px 10px;
            font-size: 11px;
        }
        QPushButton#powerBtn {
            background-color: #5b5b5b;
            border: none;
            border-radius: 56px;
            color: white;
            font-size: 28px;
            min-width: 112px;
            max-width: 112px;
            min-height: 112px;
            max-height: 112px;
        }
        QPushButton#powerBtn:hover {
            background-color: #6a6a6a;
        }
        QPushButton#powerBtn[active="true"] {
            background-color: #6c5ce7;
        }
        QPushButton#powerBtn[active="true"]:hover {
            background-color: #7f71ef;
        }
        QPushButton {
            background-color: #1e1e1e;
            border: 1px solid #2c2c2c;
            border-radius: 10px;
            padding: 8px 14px;
            color: #e0e0e0;
        }
        QPushButton:hover {
            background-color: #2a2a2a;
        }
        QPushButton:checked {
            background-color: #3d2b2b;
            border-color: #a55;
            color: #f0a0a0;
        }
        QLineEdit {
            background-color: #1a1a1a;
            border: 1px solid #2c2c2c;
            border-radius: 8px;
            padding: 8px 10px;
            color: #eee;
            selection-background-color: #6c5ce7;
        }
        QLineEdit:focus {
            border: 1px solid #6c5ce7;
        }
        QFrame#card {
            background-color: #1a1a1a;
            border: 1px solid #262626;
            border-radius: 14px;
        }
        QListWidget {
            background-color: transparent;
            border: none;
            outline: none;
        }
        QListWidget::item {
            background-color: #1a1a1a;
            border: 1px solid #262626;
            border-radius: 12px;
            padding: 10px;
            margin-bottom: 6px;
        }
        QListWidget::item:selected {
            border-color: #6c5ce7;
            background-color: #22202e;
        }
        QTextEdit {
            background-color: #161616;
            border: 1px solid #2a2a2a;
            border-radius: 8px;
            color: #aaa;
            font-size: 11px;
        }
        QCheckBox {
            spacing: 8px;
            color: #ccc;
        }
        QCheckBox::indicator {
            width: 16px; height: 16px;
            border-radius: 4px;
            border: 1px solid #444;
            background: #1a1a1a;
        }
        QCheckBox::indicator:checked {
            background: #6c5ce7;
            border-color: #6c5ce7;
        }
        QScrollArea { border: none; }
    )");
}

void MainWindow::build_home_page() {
    home_page_ = new QWidget;
    auto* root = new QVBoxLayout(home_page_);
    root->setContentsMargins(20, 16, 20, 16);
    root->setSpacing(12);

    // Top bar
    auto* top = new QHBoxLayout;
    auto* title = new QLabel("LighiCall");
    title->setObjectName("titleLabel");
    status_badge_ = new QLabel("Offline");
    status_badge_->setObjectName("badge");
    auto* settings_btn = new QPushButton("Settings");
    settings_btn->setFixedHeight(32);
    connect(settings_btn, &QPushButton::clicked, this, &MainWindow::on_settings_clicked);
    top->addWidget(title);
    top->addStretch();
    top->addWidget(status_badge_);
    top->addSpacing(8);
    top->addWidget(settings_btn);
    root->addLayout(top);

    root->addStretch(1);

    // Power button
    auto* center = new QVBoxLayout;
    center->setAlignment(Qt::AlignCenter);
    power_btn_ = new QPushButton("⏻");
    power_btn_->setObjectName("powerBtn");
    power_btn_->setCursor(Qt::PointingHandCursor);
    power_btn_->setProperty("active", false);
    connect(power_btn_, &QPushButton::clicked, this, &MainWindow::on_power_clicked);

    auto* shadow = new QGraphicsDropShadowEffect(power_btn_);
    shadow->setBlurRadius(40);
    shadow->setColor(QColor(108, 92, 231, 120));
    shadow->setOffset(0, 8);
    power_btn_->setGraphicsEffect(shadow);

    power_label_ = new QLabel("Connect");
    power_label_->setAlignment(Qt::AlignCenter);
    power_label_->setObjectName("mutedLabel");

    room_label_ = new QLabel("Room: —");
    room_label_->setAlignment(Qt::AlignCenter);
    room_label_->setObjectName("mutedLabel");

    center->addWidget(power_btn_, 0, Qt::AlignCenter);
    center->addSpacing(12);
    center->addWidget(power_label_);
    center->addWidget(room_label_);
    root->addLayout(center);

    root->addStretch(1);

    // Peers card
    auto* peers_card = new QFrame;
    peers_card->setObjectName("card");
    auto* peers_lay = new QVBoxLayout(peers_card);
    auto* peers_title = new QLabel("Participants");
    peers_title->setObjectName("mutedLabel");
    peers_list_ = new QListWidget;
    peers_list_->setMinimumHeight(90);
    peers_list_->setMaximumHeight(140);
    peers_lay->addWidget(peers_title);
    peers_lay->addWidget(peers_list_);
    root->addWidget(peers_card);

    // Stats row
    auto* stats_row = new QHBoxLayout;
    auto* down_card = new QFrame;
    down_card->setObjectName("card");
    auto* down_lay = new QVBoxLayout(down_card);
    auto* down_cap = new QLabel("↓  Network");
    down_cap->setObjectName("mutedLabel");
    stats_down_ = new QLabel("—");
    down_lay->addWidget(down_cap);
    down_lay->addWidget(stats_down_);

    auto* up_card = new QFrame;
    up_card->setObjectName("card");
    auto* up_lay = new QVBoxLayout(up_card);
    auto* up_cap = new QLabel("↑  Bitrate");
    up_cap->setObjectName("mutedLabel");
    bitrate_label_ = new QLabel("—");
    stats_up_ = new QLabel("—");
    up_lay->addWidget(up_cap);
    up_lay->addWidget(bitrate_label_);
    up_lay->addWidget(stats_up_);

    stats_row->addWidget(down_card, 1);
    stats_row->addWidget(up_card, 1);
    root->addLayout(stats_row);

    // Bottom controls
    auto* bottom = new QHBoxLayout;
    mute_btn_ = new QPushButton("Mute");
    mute_btn_->setCheckable(true);
    mute_btn_->setEnabled(false);
    connect(mute_btn_, &QPushButton::toggled, this, &MainWindow::on_mute_toggled);
    bottom->addWidget(mute_btn_);
    bottom->addStretch();
    root->addLayout(bottom);

    log_line_ = new QLabel("Ready");
    log_line_->setObjectName("mutedLabel");
    log_line_->setWordWrap(true);
    root->addWidget(log_line_);
}

void MainWindow::build_settings_page() {
    settings_page_ = new QWidget;
    auto* root = new QVBoxLayout(settings_page_);
    root->setContentsMargins(20, 16, 20, 16);

    auto* top = new QHBoxLayout;
    auto* back = new QPushButton("← Back");
    connect(back, &QPushButton::clicked, this, &MainWindow::on_back_clicked);
    auto* title = new QLabel("Settings");
    title->setObjectName("titleLabel");
    top->addWidget(back);
    top->addSpacing(12);
    top->addWidget(title);
    top->addStretch();
    root->addLayout(top);

    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    auto* box = new QWidget;
    auto* form = new QFormLayout(box);
    form->setSpacing(10);

    signal_url_edit_ = new QLineEdit("ws://127.0.0.1:8080/ws");
    room_edit_ = new QLineEdit("lobby");
    uid_edit_ = new QLineEdit;
    name_edit_ = new QLineEdit;
    stun_host_edit_ = new QLineEdit("stun.l.google.com");
    stun_port_edit_ = new QLineEdit("19302");
    local_port_edit_ = new QLineEdit("0");
    auto_stun_check_ = new QCheckBox("Auto STUN after connect");
    auto_stun_check_->setChecked(true);
    auto_join_check_ = new QCheckBox("Auto join room after connect");
    auto_join_check_->setChecked(true);

    form->addRow("Signaling URL", signal_url_edit_);
    form->addRow("Room", room_edit_);
    form->addRow("User ID", uid_edit_);
    form->addRow("Display name", name_edit_);
    form->addRow("STUN host", stun_host_edit_);
    form->addRow("STUN port", stun_port_edit_);
    form->addRow("Local UDP port", local_port_edit_);
    form->addRow(auto_stun_check_);
    form->addRow(auto_join_check_);

    scroll->setWidget(box);
    root->addWidget(scroll, 1);

    auto* apply = new QPushButton("Save");
    connect(apply, &QPushButton::clicked, this, &MainWindow::on_apply_settings);
    root->addWidget(apply);

    advanced_log_ = new QTextEdit;
    advanced_log_->setReadOnly(true);
    advanced_log_->setPlaceholderText("Event log…");
    advanced_log_->setFixedHeight(120);
    root->addWidget(advanced_log_);
}

void MainWindow::set_connected_ui(bool on) {
    media_on_ = on;
    power_btn_->setProperty("active", on);
    power_btn_->style()->unpolish(power_btn_);
    power_btn_->style()->polish(power_btn_);
    power_label_->setText(on ? "Disconnect" : "Connect");
    mute_btn_->setEnabled(on);
    if (!on) {
        mute_btn_->setChecked(false);
        status_badge_->setText("Offline");
        status_badge_->setObjectName("badge");
        status_badge_->style()->unpolish(status_badge_);
        status_badge_->style()->polish(status_badge_);
        room_label_->setText("Room: —");
        peers_list_->clear();
    } else {
        status_badge_->setText("Live");
        status_badge_->setObjectName("badgeOn");
        status_badge_->style()->unpolish(status_badge_);
        status_badge_->style()->polish(status_badge_);
    }
}

void MainWindow::auto_start_flow() {
    bool ok = false;
    const uint16_t port = local_port_edit_->text().toUShort(&ok);
    if (!ok) {
        on_status("Invalid local port in settings");
        return;
    }

    if (!controller_->start_media(port)) {
        set_connected_ui(false);
        return;
    }
    set_connected_ui(true);

    if (auto_stun_check_->isChecked()) {
        bool sok = false;
        const auto sport = stun_port_edit_->text().toUShort(&sok);
        controller_->refresh_public_address(
            stun_host_edit_->text().trimmed(),
            sok ? sport : 19302);
    }

    const QString url = signal_url_edit_->text().trimmed();
    if (!url.isEmpty()) {
        controller_->connect_signaling(url);
        signaling_on_ = true;
    }

    if (auto_join_check_->isChecked()) {
        // small delay so WS can connect
        QTimer::singleShot(400, this, [this]() {
            controller_->join_room(
                room_edit_->text().trimmed(),
                uid_edit_->text().trimmed(),
                name_edit_->text().trimmed());
            room_label_->setText(QString("Room: %1").arg(room_edit_->text().trimmed()));
        });
    }
}

void MainWindow::on_power_clicked() {
    if (media_on_) {
        controller_->stop_media();
        signaling_on_ = false;
        set_connected_ui(false);
        on_status("Disconnected");
        return;
    }
    auto_start_flow();
}

void MainWindow::on_mute_toggled(bool checked) {
    controller_->set_muted(checked);
    mute_btn_->setText(checked ? "Unmute" : "Mute");
}

void MainWindow::on_settings_clicked() {
    stack_->setCurrentWidget(settings_page_);
}

void MainWindow::on_back_clicked() {
    stack_->setCurrentWidget(home_page_);
}

void MainWindow::on_apply_settings() {
    on_status("Settings saved");
    stack_->setCurrentWidget(home_page_);
}

void MainWindow::on_status(const QString& text) {
    log_line_->setText(text);
    if (advanced_log_) {
        advanced_log_->append(text);
    }
}

void MainWindow::on_stats(const QString& text) {
    // Parse rough info from controller stats string
    stats_down_->setText(text.left(80));
    if (controller_) {
        bitrate_label_->setText(QString("%1 kbps").arg(controller_->current_bitrate() / 1000));
    }
    stats_up_->setText(text.contains("No peers") ? "No peers" : "Peers active");
}

void MainWindow::on_refresh_peers() {
    if (!controller_ || !media_on_) return;
    // NetworkEngine peer ids are not exposed as names fully; show ids from stats line later.
    // For now keep list updated via status join messages only — minimal: show count from stats.
}

} // namespace lighicall
