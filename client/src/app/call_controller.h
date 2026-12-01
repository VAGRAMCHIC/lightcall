#pragma once

#include "audio/audio_engine.h"
#include "net/network_engine.h"

#include <QObject>
#include <QString>
#include <memory>

namespace lighicall {

class CallController : public QObject {
    Q_OBJECT
public:
    explicit CallController(QObject* parent = nullptr);
    ~CallController() override;

    bool start_media(uint16_t local_port = 0);
    void stop_media();

    void add_peer(const QString& user_id, const QString& ip, uint16_t port);
    void remove_peer(const QString& user_id);
    void clear_peers();

    bool is_running() const;
    uint16_t local_port() const;

    // Mute
    void set_muted(bool muted);
    bool is_muted() const { return muted_; }

signals:
    void status_changed(const QString& text);
    void stats_updated(const QString& text);

private:
    void on_encoded(const uint8_t* data, size_t len,
                    uint16_t sequence, uint8_t timestamp,
                    bool dtx, bool marker);

    void on_voice_received(const uint8_t* payload, size_t len,
                           uint16_t sequence, bool fec, bool dtx, bool marker);

    std::unique_ptr<AudioEngine>   audio_;
    std::unique_ptr<NetworkEngine> net_;
    bool muted_ = false;
    uint16_t local_port_ = 0;
};

} // namespace lighicall
