// The built-in PRO ad-hoc server: one player who floods it does not hold up the others (run_adhoc_pro_server.sh).
#include "hle/psp_adhoc_pro_server.h"

#include <arpa/inet.h>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>
#include <vector>

static int dial(int port) {
    const int s = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(uint16_t(port)); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (connect(s, (sockaddr*)&a, sizeof a) != 0) { perror("connect"); return -1; }
    return s;
}
static void login(int s, uint8_t id) {
    uint8_t p[144] = {1};
    p[1] = 2; p[6] = id; std::memcpy(p + 7, "Player", 6); std::memcpy(p + 135, "ULUS10566", 9);
    (void)!write(s, p, sizeof p);
}

int main() {
    using clk = std::chrono::steady_clock;
    const int port = 20000 + getpid() % 20000;
    if (!psp_adhoc_pro_server::start(port)) return 2;
    int bad = 0;
    // whole messages and pieces of one, in one stream
    const int f = dial(port), g = dial(port);
    login(f, 1); login(g, 2);
    std::vector<uint8_t> flood(6u << 20, 0);   // pings
    std::atomic<bool> stop{false};
    std::thread t([&] { size_t o = 0; while (!stop && o < flood.size()) { const ssize_t n = send(f, flood.data() + o, std::min<size_t>(65536, flood.size() - o), MSG_NOSIGNAL); if (n <= 0) break; o += size_t(n); } });
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    const auto t0 = clk::now();
    const uint8_t scan = 4;
    (void)!write(g, &scan, 1);
    timeval tv{5, 0}; setsockopt(g, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    uint8_t r = 0;
    const bool got = recv(g, &r, 1, 0) == 1 && r == 5;
    const double ms = std::chrono::duration<double, std::milli>(clk::now() - t0).count();
    std::printf("%s another player is answered during a flood (%.0f ms)\n", got && ms < 500 ? "ok  " : "FAIL", ms);
    bad += !(got && ms < 500);
    stop = true;
    shutdown(f, SHUT_RDWR);
    t.join();
    // a message in two pieces, after pings
    const uint8_t a[] = {0, 0, 2, 'A', 'B'}, b[] = {'C', 0, 0, 0, 0, 0, 0};
    (void)!write(g, a, sizeof a); std::this_thread::sleep_for(std::chrono::milliseconds(150)); (void)!write(g, b, sizeof b);
    uint8_t bss[7] = {0};
    const bool conn = recv(g, bss, 7, MSG_WAITALL) == 7 && bss[0] == 6;
    std::printf("%s a message that arrives in two pieces\n", conn ? "ok  " : "FAIL");
    bad += !conn;
    std::fflush(stdout);
    _exit(bad != 0);
}
