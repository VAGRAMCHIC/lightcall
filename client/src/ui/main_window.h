#pragma once

#include <QMainWindow>
#include <QLineEdit>
#include <QPushButton>
#include <QLabel>
#include <QTextEdit>
#include <QListWidget>
#include <QStackedWidget>
#include <QFrame>
#include <QCheckBox>

namespace lighicall {

class CallController;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(CallController* controller, QWidget* parent = nullptr);

private slots:
    void on_power_clicked();
    void on_mute_toggled(bool checked);
    void on_settings_clicked();
    void on_back_clicked();
    void on_apply_settings();
    void on_status(const QString& text);
    void on_stats(const QString& text);
    void on_refresh_peers();

private:
    void build_home_page();
    void build_settings_page();
    void apply_dark_theme();
    void set_connected_ui(bool on);
    void auto_start_flow();

    CallController* controller_;

    QStackedWidget* stack_ = nullptr;

    // Home
    QWidget*     home_page_ = nullptr;
    QPushButton* power_btn_ = nullptr;
    QLabel*      power_label_ = nullptr;
    QLabel*      status_badge_ = nullptr;
    QLabel*      room_label_ = nullptr;
    QLabel*      stats_down_ = nullptr;
    QLabel*      stats_up_ = nullptr;
    QLabel*      bitrate_label_ = nullptr;
    QListWidget* peers_list_ = nullptr;
    QPushButton* mute_btn_ = nullptr;
    QLabel*      log_line_ = nullptr;

    // Settings
    QWidget*   settings_page_ = nullptr;
    QLineEdit* signal_url_edit_ = nullptr;
    QLineEdit* room_edit_ = nullptr;
    QLineEdit* uid_edit_ = nullptr;
    QLineEdit* name_edit_ = nullptr;
    QLineEdit* stun_host_edit_ = nullptr;
    QLineEdit* stun_port_edit_ = nullptr;
    QLineEdit* local_port_edit_ = nullptr;
    QCheckBox* auto_stun_check_ = nullptr;
    QCheckBox* auto_join_check_ = nullptr;
    QTextEdit* advanced_log_ = nullptr;

    bool media_on_ = false;
    bool signaling_on_ = false;
};

} // namespace lighicall
