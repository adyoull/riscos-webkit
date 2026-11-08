// Two libdatachannel peers in one program: ICE (host candidates), DTLS
// on Mbed TLS, SCTP, a data channel each way. Prints each step and
// PASS/FAIL. Run on RISC OS: *dctest [log file]
//
// Copyright (c) 2026 Andrew Youll. BSD-2-Clause.
#include <rtc/rtc.hpp>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <memory>
#include <thread>

static FILE *out = stdout;
#define SAY(...) do { fprintf(out, __VA_ARGS__); fputc('\n', out); fflush(out); } while (0)

int main(int argc, char **argv)
{
    if (argc > 1 && !(out = fopen(argv[1], "w"))) out = stdout;
    rtc::InitLogger(rtc::LogLevel::Info, [](rtc::LogLevel, std::string m) { SAY("  log: %s", m.c_str()); });
    rtc::Configuration config; // no STUN: two peers on this machine
    auto pc1 = std::make_shared<rtc::PeerConnection>(config);
    auto pc2 = std::make_shared<rtc::PeerConnection>(config);
    std::weak_ptr<rtc::PeerConnection> w1 = pc1, w2 = pc2;

    pc1->onLocalDescription([w2](rtc::Description d) { SAY("pc1 offer (%s)", d.typeString().c_str()); if (auto p = w2.lock()) p->setRemoteDescription(d); });
    pc1->onLocalCandidate([w2](rtc::Candidate c) { SAY("pc1 candidate %s", std::string(c).c_str()); if (auto p = w2.lock()) p->addRemoteCandidate(c); });
    pc2->onLocalDescription([w1](rtc::Description d) { SAY("pc2 answer (%s)", d.typeString().c_str()); if (auto p = w1.lock()) p->setRemoteDescription(d); });
    pc2->onLocalCandidate([w1](rtc::Candidate c) { SAY("pc2 candidate %s", std::string(c).c_str()); if (auto p = w1.lock()) p->addRemoteCandidate(c); });
    pc1->onStateChange([](rtc::PeerConnection::State s) { SAY("pc1 state %d", (int)s); });
    pc2->onStateChange([](rtc::PeerConnection::State s) { SAY("pc2 state %d", (int)s); });

    std::atomic<int> got{0};
    std::shared_ptr<rtc::DataChannel> dc2;
    pc2->onDataChannel([&](std::shared_ptr<rtc::DataChannel> dc) {
        SAY("pc2 got channel \"%s\"", dc->label().c_str());
        dc->onMessage([&, wdc = std::weak_ptr<rtc::DataChannel>(dc)](rtc::message_variant m) {
            if (auto *s = std::get_if<std::string>(&m)) { SAY("pc2 received: %s", s->c_str()); got |= 1;
                if (auto d = wdc.lock()) d->send("Hello from pc2"); }
        });
        dc2 = dc;
    });
    auto dc1 = pc1->createDataChannel("test");
    dc1->onOpen([&]() { SAY("pc1 channel open"); dc1->send("Hello from pc1"); });
    dc1->onMessage([&](rtc::message_variant m) { if (auto *s = std::get_if<std::string>(&m)) { SAY("pc1 received: %s", s->c_str()); got |= 2; } });

    for (int i = 0; i < 300 && got != 3; i++) std::this_thread::sleep_for(std::chrono::milliseconds(100));
    SAY(got == 3 ? "PASS: data channel messages both ways" : "FAIL (got=%d)", got.load());
    dc1->close(); if (dc2) dc2->close(); pc1->close(); pc2->close();
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    rtc::Cleanup().wait_for(std::chrono::seconds(5));
    SAY("done");
    return got == 3 ? 0 : 1;
}
