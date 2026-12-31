#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "rrc_client_status.h"

// What the client core needs from around it. All engine side, except AudioLock and ToneSource.

namespace rrc {

using Ipv4 = std::array<uint8_t, 4>;

enum class SocketKind : uint8_t { kSip, kRtp, kRadio };
inline constexpr size_t kSocketKinds = 3;

class Network {
public:
    // Bound to local_port on any address. Each datagram comes back through Session::datagram()
    virtual bool open(SocketKind kind, uint16_t local_port, uint8_t tos) = 0;
    virtual void close(SocketKind kind) = 0;
    virtual bool send(SocketKind kind, const Ipv4 &address, uint16_t port, std::span<const uint8_t> data) = 0;
    // Starts a lookup and returns at once. The answer is Session::name_resolved()
    virtual void resolve(const char *host) = 0;

protected:
    ~Network() = default;
};

// The CAT link to the display
class CatOutput {
public:
    virtual void write(std::span<const uint8_t> data) = 0;

protected:
    ~CatOutput() = default;
};

// Held by whoever touches the state the audio task shares. Sections nest
class AudioLock {
public:
    virtual void lock() = 0;
    virtual void unlock() = 0;

protected:
    ~AudioLock() = default;
};

class AudioGuard {
public:
    explicit AudioGuard(AudioLock &lock) : lock_(lock) { lock_.lock(); }
    ~AudioGuard() { lock_.unlock(); }
    AudioGuard(const AudioGuard &) = delete;
    AudioGuard &operator=(const AudioGuard &) = delete;

private:
    AudioLock &lock_;
};

// The sidetone on the speaker and in the PC's sound, each with its own level
struct ToneSample {
    struct Side {
        bool active = false;  // Replaces the sound that is there
        int16_t level = 0;

        void replace(int16_t &sound) const {
            if (active) {
                sound = level;
            }
        }
    };
    Side speaker;
    Side pc;
};

// The sidetone, called from the audio task
class ToneSource {
public:
    // False: there is no tone, nothing was written, and the sound stays as it is
    [[nodiscard]] virtual bool render_tone(std::span<ToneSample> samples) = 0;

protected:
    ~ToneSource() = default;
};

// The sound received from the radio unit
struct ReceiveStats {
    uint32_t frames = 0;          // Audio frames, over all calls
    uint32_t lost = 0;            // Sent by the radio unit and not arrived, over all calls
    uint32_t late = 0;            // Arrived too late to be played, over all calls
    uint32_t longest_gap_ms = 0;  // Between two frames of an unbroken stream, since the stats were taken last
    bool keep_alive_only = false;  // Muted, audio off or the radio unit transmitting: a frame a second
    // Of the jitter buffer, over all calls
    uint32_t overflow = 0;    // Frames dropped on arrival because it was full
    uint32_t underrun = 0;    // It ran empty while the stream went on
    uint32_t gap_filled = 0;  // Packet times of silence in place of a missing frame
    uint32_t queue_min = 0;   // Fewest frames at playout, the one taken included. 0: none yet
    uint32_t queue_max = 0;   // Most frames waiting behind the one playing
};

class ClientListener {
public:
    virtual void status(const ConnectionStatus &status) = 0;  // At each change of any of it
    // At each change of who holds PTT
    virtual void ptt(PttState state) = 0;
    // One line of OpenRRC's log. Never holds the password
    virtual void log(const char *text) = 0;

protected:
    ~ClientListener() = default;
};

}  // namespace rrc
