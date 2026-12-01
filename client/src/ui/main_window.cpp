#include "main_window.h"
#include "app/call_controller.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGroupBox>
#include <QFormLayout>
#include <QMessageBox>

namespace lighicall {

MainWindow::MainWindow(CallController* controller, QWidget* parent)
    : QMainWindow(parent)
    , controller_(controller)
{
    setWindowTitle("LighiCall");
    resize(560, 560);

    auto* central = new QWidget(this);
    setCentralWidget(central);
    auto* main_layout = new QVBoxLayout(central);

    // Local media
    auto* local_group = new QGroupBox("Local media");
    auto* local_form = new QFormLayout(local_group);
    local_port_edit_ = new QLineEdit("0");
    local_port_edit_->setPlaceholderText("0 = ephemeral");
    local_form->addRow("UDP port:", local_port_edit_);
    main_layout->addWidget(local_group);

    // Signaling
    auto* sig_group = new QGroupBox("Signaling");
    auto* sig_form = new QFormLayout(sig_group);
    signal_url_edit_ = new QLineEdit("ws://127.0.0.1:8080/ws");
    room_edit_ = new QLineEdit("lobby");
    uid_edit_  = new QLineEdit("user1");
    name_edit_ = new QLineEdit("User 1");
    sig_form->addRow("Server:", signal_url_edit_);
    sig_form->addRow("Room:", room_edit_);
    sig_form->addRow("User ID:", uid_edit_);
    sig_form->addRow("Name:", name_edit_);
    auto* sig_btns = new QHBoxLayout;
    signal_connect_btn_ = new QPushButton("Connect");
    join_btn_ = new QPushButton("Join room");
    join_btn_->setEnabled(false);
    sig_btns->addWidget(signal_connect_btn_);
    sig_btns->addWidget(join_btn_);
    sig_form->addRow(sig_btns);
    main_layout->addWidget(sig_group);

    // Manual peer
    auto* peer_group = new QGroupBox("Manual peer (optional)");
    auto* peer_form = new QFormLayout(peer_group);
    peer_id_edit_   = new QLineEdit("peer1");
    peer_ip_edit_   = new QLineEdit("127.0.0.1");
    peer_port_edit_ = new QLineEdit("0");
    peer_form->addRow("User ID:", peer_id_edit_);
    peer_form->addRow("IP:", peer_ip_edit_);
    peer_form->addRow("Port:", peer_port_edit_);
    main_layout->addWidget(peer_group);

    // Buttons
    auto* btn_layout = new QHBoxLayout;
    start_btn_    = new QPushButton("Start media");
    add_peer_btn_ = new QPushButton("Add Peer");
    mute_btn_     = new QPushButton("Mute");
    mute_btn_->setCheckable(true);
    add_peer_btn_->setEnabled(false);
    mute_btn_->setEnabled(false);
    btn_layout->addWidget(start_btn_);
    btn_layout->addWidget(add_peer_btn_);
    btn_layout->addWidget(mute_btn_);
    main_layout->addLayout(btn_layout);

    status_label_ = new QLabel("Stopped");
    stats_label_  = new QLabel("—");
    main_layout->addWidget(status_label_);
    main_layout->addWidget(stats_label_);

    log_ = new QTextEdit;
    log_->setReadOnly(true);
    main_layout->addWidget(log_, 1);

    connect(start_btn_, &QPushButton::clicked, this, &MainWindow::on_start_stop);
    connect(add_peer_btn_, &QPushButton::clicked, this, &MainWindow::on_add_peer);
    connect(mute_btn_, &QPushButton::toggled, this, &MainWindow::on_mute_toggled);
    connect(signal_connect_btn_, &QPushButton::clicked, this, &MainWindow::on_connect_signaling);
    connect(join_btn_, &QPushButton::clicked, this, &MainWindow::on_join_room);

    connect(controller_, &CallController::status_changed, this, &MainWindow::on_status);
    connect(controller_, &CallController::stats_updated,  this, &MainWindow::on_stats);
}

void MainWindow::on_start_stop() {
    if (controller_->is_running()) {
        controller_->stop_media();
        start_btn_->setText("Start media");
        add_peer_btn_->setEnabled(false);
        mute_btn_->setEnabled(false);
        mute_btn_->setChecked(false);
        join_btn_->setEnabled(false);
    } else {
        bool ok = false;
        const uint16_t port = local_port_edit_->text().toUShort(&ok);
        if (!ok) {
            QMessageBox::warning(this, "LighiCall", "Invalid local port");
            return;
        }
        if (controller_->start_media(port)) {
            start_btn_->setText("Stop");
            add_peer_btn_->setEnabled(true);
            mute_btn_->setEnabled(true);
            join_btn_->setEnabled(true);
        }
    }
}

void MainWindow::on_add_peer() {
    const QString uid = peer_id_edit_->text().trimmed();
    const QString ip  = peer_ip_edit_->text().trimmed();
    bool ok = false;
    const uint16_t port = peer_port_edit_->text().toUShort(&ok);
    if (uid.isEmpty() || ip.isEmpty() || !ok || port == 0) {
        QMessageBox::warning(this, "LighiCall", "Need user id, IP and valid port");
        return;
    }
    controller_->add_peer(uid, ip, port);
}

void MainWindow::on_mute_toggled(bool checked) {
    controller_->set_muted(checked);
    mute_btn_->setText(checked ? "Unmute" : "Mute");
}

void MainWindow::on_connect_signaling() {
    const QString url = signal_url_edit_->text().trimmed();
    if (url.isEmpty()) return;
    controller_->connect_signaling(url);
}

void MainWindow::on_join_room() {
    if (!controller_->is_running()) {
        QMessageBox::warning(this, "LighiCall", "Start media first (need local UDP port)");
        return;
    }
    controller_->join_room(room_edit_->text().trimmed(),
                           uid_edit_->text().trimmed(),
                           name_edit_->text().trimmed());
}

void MainWindow::on_status(const QString& text) {
    status_label_->setText(text);
    log_->append(text);
}

void MainWindow::on_stats(const QString& text) {
    stats_label_->setText(text);
}

} // namespace lighicall
