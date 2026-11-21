#include "network/network.h"
#include <string>
#include <vector>

static std::vector<std::string> s_sent_messages;

bool bunny_network_send_text(const char* text) {
    if (text) {
        s_sent_messages.push_back(text);
        return true;
    }
    return false;
}

void bunny_network_init(void) {}
void bunny_network_connect(void) {}
bool bunny_network_ws_connected(void) { return true; }

bool bunny_wifi_init(void) { return true; }
bool bunny_wifi_connected(void) { return true; }
const char* bunny_wifi_get_ip(void) { return "127.0.0.1"; }
bool bunny_wifi_connect_wait(uint32_t timeout_ms) { (void)timeout_ms; return true; }
void bunny_wifi_stop(void) {}
