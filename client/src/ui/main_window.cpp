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
    resize(520, 420);

    auto* central = new QWidget(this);
    setCentralWidget(central);
    auto* main_layout = new QVBoxLayout(central);

    // --- Local ---
    auto* local_group = new QGroupBox("Local");
    auto* local_form = new QFormLayout(local_group);
    local_port_edit_ = new QLineEdit("0");
    local_port_edit_->setPlaceholderText("0 = ephemeral");
    local_form->addRow("UDP port:", local_port_edit_);
    main_layout->addWidget(local_group);

    // --- Peer ---
    auto* peer_group = new QGroupBox("Add Peer (P2P)");
    auto* peer_form = new QFormLayout(peer_group);
    peer_id_edit_   = new QLineEdit("peer1");
    peer_ip_edit_   = new QLineEdit("127.0.0.1");
    peer_port_edit_ = new QLineEdit("0");
    peer_form->addRow("User ID:", peer_id_edit_);
    peer_form->addRow("IP:", peer_ip_edit_);
    peer_form->addRow("Port:", peer_port_edit_);
    main_layout->addWidget(peer_group);

    // --- Buttons ---
    auto* btn_layout = new QHBoxLayout;
    start_btn_    = new QPushButton("Start");
    add_peer_btn_ = new QPushButton("Add Peer");
    mute_btn_     = new QPushButton("Mute");
    mute_btn_->setCheckable(true);
    add_peer_btn_->setEnabled(false);
    mute_btn_->setEnabled(false);

    btn_layout->addWidget(start_btn_);
    btn_layout->addWidget(add_peer_btn_);
    btn_layout->addWidget(mute_btn_);
    main_layout->addLayout(btn_layout);

    // --- Status ---
    status_label_ = new QLabel("Stopped");
    stats_label_  = new QLabel("—");
    main_layout->addWidget(status_label_);
    main_layout->addWidget(stats_label_);

    // --- Log ---
    log_ = new QTextEdit;
    log_->setReadOnly(true);
    main_layout->addWidget(log_, 1);

    // Connections
    connect(start_btn_, &QPushButton::clicked, this, &MainWindow::on_start_stop);
    connect(add_peer_btn_, &QPushButton::clicked, this, &MainWindow::on_add_peer);
    connect(mute_btn_, &QPushButton::toggled, this, &MainWindow::on_mute_toggled);

    connect(controller_, &CallController::status_changed, this, &MainWindow::on_status);
    connect(controller_, &CallController::stats_updated,  this, &MainWindow::on_stats);
}

void MainWindow::on_start_stop() {
    if (controller_->is_running()) {
        controller_->stop_media();
        start_btn_->setText("Start");
        add_peer_btn_->setEnabled(false);
        mute_btn_->setEnabled(false);
        mute_btn_->setChecked(false);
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
            // Show actual bound port
            peer_port_edit_->setPlaceholderText(
                QString::number(controller_->local_port()));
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

void MainWindow::on_status(const QString& text) {
    status_label_->setText(text);
    log_->append(text);
}

void MainWindow::on_stats(const QString& text) {
    stats_label_->setText(text);
}

} // namespace lighicall
