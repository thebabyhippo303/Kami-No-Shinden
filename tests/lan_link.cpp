// SPDX-License-Identifier: GPL-3.0-only
// Two LAN ends on this device: finding each other, the hand-over at the start, the pads of each field, and the ports they talk from
// (a firewall lets an answer in only when it comes back on the ports of the question).
#include "gc_lan.h"
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
using socklen = int;
static void shut(int s) { closesocket(SOCKET(s)); }
#else
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
using socklen = socklen_t;
static void shut(int s) { close(s); }
#endif
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

using namespace kami;

static void check(bool pass, const std::string& label) {
    if (pass) return;
    std::fprintf(stderr, "LAN check failed: %s\n", label.c_str());
    std::_Exit(1);
}

static int raw(uint16_t port) {
    const int s = int(socket(AF_INET, SOCK_DGRAM, 0));
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    check(bind(s, reinterpret_cast<sockaddr*>(&a), sizeof a) == 0, "a port of the test's own");
    return s;
}

// The next packet of `type` within five seconds, and the port it came from.
static std::vector<uint8_t> take(int s, uint8_t type, sockaddr_in& from) {
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (std::chrono::steady_clock::now() < until) {
        fd_set set;
        FD_ZERO(&set);
#ifdef _WIN32
        FD_SET(SOCKET(s), &set);
#else
        FD_SET(s, &set);
#endif
        timeval tv{0, 200000};
        if (select(s + 1, &set, nullptr, nullptr, &tv) <= 0) continue;
        std::vector<uint8_t> b(2048);
        socklen len = sizeof from;
        const auto n = recvfrom(s, reinterpret_cast<char*>(b.data()), 2048, 0, reinterpret_cast<sockaddr*>(&from), &len);
        if (n >= 10 && !std::memcmp(b.data(), "KMGL", 4) && b[5] == type) { b.resize(size_t(n)); return b; }
    }
    return {};
}

static LanIdentity game() {
    LanIdentity id;
    std::memcpy(id.game_id, "TEST01", 6);
    id.disc = 11; id.core = 12; id.host = 13; id.options = 14;
    return id;
}

static LanPad pad(uint64_t field, int who) {
    LanPad p;
    p.buttons = uint16_t(field * 7 + unsigned(who));
    p.x = int8_t(field);
    p.r = uint8_t(who);
    return p;
}

// A host and a joiner through the hand-over and 300 fields.
static void session(uint16_t port, const std::string& address, const std::string& label) {
    std::vector<uint8_t> card(100000), got;
    for (size_t i = 0; i < card.size(); ++i) card[i] = uint8_t(i * 31 >> 3);
    const std::vector<uint8_t> sent = card;
    uint64_t clock = 123456789012345ull, got_clock = 0;
    const auto play = [&](bool host, std::vector<uint8_t>& c, uint64_t& k) {
        Lan lan;
        LanConfig cfg;
        cfg.host = host;
        cfg.port = port;
        cfg.join_addr = host ? "" : address;
        cfg.name = host ? "one" : "two";
        std::string error;
        check(lan.start(cfg, game(), c, k, error), label + ": " + error);
        for (uint64_t f = 0; f < 300; ++f) {
            LanPad out[2];
            check(lan.exchange(f, pad(f, host ? 1 : 2), out, error), label + ": field " + std::to_string(f) + ": " + error);
            for (int p = 0; p < 2 && f >= 3; ++p) {
                const LanPad want = pad(f - 3, p + 1);
                check(out[p].buttons == want.buttons && out[p].x == want.x && out[p].r == want.r, label + ": the pads of a field");
            }
        }
    };
    std::thread host([&] { play(true, card, clock); });
    play(false, got, got_clock);
    host.join();
    check(got == sent && got_clock == clock, label + ": the memory card and the clock");
}

int main() {
#ifdef _WIN32
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
#endif
    const uint16_t port = uint16_t(40000 + std::chrono::steady_clock::now().time_since_epoch().count() / 1000 % 10000 * 2);
    session(port, "", "found by itself");
    session(port, "127.0.0.1", "by address");

    sockaddr_in from{};
    {   // Something else has the announcements' port: the host announces from its game port, and the joiner finds it by asking.
        const int other = raw(uint16_t(port + 1));
        std::thread both([&] { session(port, "", "by asking"); });
        check(!take(other, 1, from).empty() && ntohs(from.sin_port) == port, "announcements come from the game's port");
        both.join();
        shut(other);
    }
    {   // The joiner asks, listens and plays from the announcements' port.
        const int host = raw(port);
        std::string error;
        std::thread joiner([&] {
            Lan lan;
            LanConfig cfg;
            cfg.port = port;
            std::vector<uint8_t> card;
            uint64_t clock = 0;
            check(!lan.start(cfg, game(), card, clock, error), "a refused joiner does not start");
        });
        std::vector<uint8_t> p = take(host, 13, from);
        check(!p.empty() && ntohs(from.sin_port) == port + 1, "the question comes from the announcements' port");
        std::vector<uint8_t> answer(p.begin(), p.begin() + 18);
        answer[5] = 1;
        answer.push_back(uint8_t(port));
        answer.push_back(uint8_t(port >> 8));
        answer.resize(answer.size() + 32);
        sendto(host, reinterpret_cast<const char*>(answer.data()), int(answer.size()), 0, reinterpret_cast<sockaddr*>(&from), sizeof from);
        p = take(host, 2, from);
        check(!p.empty() && ntohs(from.sin_port) == port + 1, "the joiner talks from the announcements' port");
        p.resize(10);
        p[5] = 3;
        const char why[96] = "no";
        p.insert(p.end(), why, why + 96);
        sendto(host, reinterpret_cast<const char*>(p.data()), int(p.size()), 0, reinterpret_cast<sockaddr*>(&from), sizeof from);
        joiner.join();
        check(error == "LAN: the host refused: no", "the host's reason: " + error);
        shut(host);
    }
    {   // A port somebody else has is reported, not shared.
        const int other = raw(port);
        Lan lan;
        LanConfig cfg;
        cfg.host = true;
        cfg.port = port;
        std::vector<uint8_t> card;
        uint64_t clock = 0;
        std::string error;
        check(!lan.start(cfg, game(), card, clock, error) && error.find("in use") != std::string::npos, "a port in use");
        shut(other);
    }
    std::puts("lan link: ok");
    return 0;
}
