#pragma once

#include <QMainWindow>
#include <QLineEdit>
#include <QPushButton>
#include <QLabel>
#include <QTextEdit>

namespace lighicall {

class CallController;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(CallController* controller, QWidget* parent = nullptr);

private slots:
    void on_start_stop();
    void on_add_peer();
    void on_mute_toggled(bool checked);
    void on_status(const QString& text);
    void on_stats(const QString& text);

private:
    CallController* controller_;

    QLineEdit*   local_port_edit_;
    QLineEdit*   peer_id_edit_;
    QLineEdit*   peer_ip_edit_;
    QLineEdit*   peer_port_edit_;
    QPushButton* start_btn_;
    QPushButton* add_peer_btn_;
    QPushButton* mute_btn_;
    QLabel*      status_label_;
    QLabel*      stats_label_;
    QTextEdit*   log_;
};

} // namespace lighicall
