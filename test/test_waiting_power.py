"""Exercise the real activity polling hints with host stand-ins for the radio and UI."""
from pathlib import Path
import subprocess
import tempfile
import unittest

SRC = Path(__file__).resolve().parents[1] / "src"


def method(path, signature):
    source = (SRC / path).read_text()
    start = source.index(signature)
    opening = source.index("{", start)
    depth = 1
    end = opening + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end].replace(" override", "")


class WaitingPowerTest(unittest.TestCase):
    def check_cpp(self, code):
        with tempfile.TemporaryDirectory() as temp:
            binary = Path(temp) / "check"
            subprocess.run(["c++", "-std=c++20", "-I", SRC, "-x", "c++", "-", "-o", binary],
                           input=code, text=True, check=True)
            subprocess.run([binary], check=True)

    def test_idle_grace_starts_after_long_download_and_excludes_polls(self):
        callback = method("network/CrossPointWebServer.cpp",
                          "server->addMiddleware([this](WebServer& s, Middleware::Callback next)")
        self.check_cpp(f"""
            #include "network/TransferResult.h"
            #include <functional>
            #include <string>
            enum HTTPMethod {{HTTP_GET, HTTP_HEAD, HTTP_OPTIONS, HTTP_PROPFIND}};
            struct Middleware {{ using Callback = std::function<bool()>; }};
            struct WebServer {{
              HTTPMethod verb = HTTP_GET;
              HTTPMethod method() {{ return verb; }}
              std::string uri() {{ return "/download"; }}
              std::function<bool(WebServer&, Middleware::Callback)> handler;
              void addMiddleware(decltype(handler) callback) {{ handler = callback; }}
            }};
            unsigned now = 1;
            unsigned millis() {{ return now; }}
            struct Test {{
              TransferResult transferResult = TransferResult::Waiting;
              unsigned lastClientActivityAt = 0, lastClientRequestAt = 0;
              void install(WebServer* server) {{ {callback}); }}
            }};
            int main() {{
              WebServer server;
              Test test;
              test.install(&server);
              if (!server.handler(server, [] {{ now += 181000; return true; }})) return 1;
              if (test.lastClientRequestAt != now || test.lastClientActivityAt != now) return 2;
              if (test.transferResult != TransferResult::ClientSeen) return 4;
              test.transferResult = TransferResult::Waiting;
              server.verb = HTTP_HEAD;
              ++now;
              if (server.handler(server, [] {{ return false; }})) return 3;
              if (test.transferResult != TransferResult::Waiting) return 5;
              return test.lastClientRequestAt == now || test.lastClientActivityAt != now;
            }}
        """)

    def test_closed_lid_defers_wifi_paint_but_keeps_serving(self):
        path = "activities/network/CrossPointWebServerActivity.cpp"
        loop = method(path, "void CrossPointWebServerActivity::loop()")
        bars = method(path, "int barsForRssi(")
        self.check_cpp(f"""
            #include <algorithm>
            #include <cassert>
            #include <atomic>
            #define FREEINK_DEVICE_DYADINK 1
            #include "dyadink/AwakeHold.h"
            #include "dyadink/TransferStatus.h"
            struct RenderLock {{
              enum class Mode {{ Try }};
              RenderLock(Mode) {{}}
              bool ownsLock() {{ return true; }}
            }};
            void yield() {{}}
            #define LOG_DBG(...)
            void resetTaskWatchdogIfSubscribed() {{}}
            unsigned now = 2100;
            unsigned millis() {{ return now; }}
            struct {{ bool closed = true; bool isClosed() {{ return closed; }} }} halLid;
            enum wl_status_t {{ WL_CONNECTED, WL_DISCONNECTED }};
            struct {{
              wl_status_t connection = WL_CONNECTED;
              int dbm = -50;
              wl_status_t status() {{ return connection; }}
              int RSSI() {{ return dbm; }}
            }} WiFi;
            struct MappedInputManager {{
              enum class Button {{ Back }};
              void update(bool) {{}}
              bool wasReleased(Button) {{ return false; }}
              bool wasHomeGesture() {{ return false; }}
            }} mappedInput;
            enum class WebServerActivityState {{ SERVER_RUNNING, SHUTTING_DOWN }};
            struct Server {{
              std::atomic<bool>* duringPoll = nullptr;
              int polls = 0;
              void processNextRequest() {{}}
              bool isRunning() {{ return true; }}
              bool busy = false;
              TransferResult result = TransferResult::Waiting;
              TransferResult lastTransfer() {{ return result; }}
              bool needsFastPolling() {{ return busy; }}
              void handleClient() {{ assert(duringPoll->load()); ++polls; }}
            }} server;
            struct CrossPointWebServerActivity {{
              transfer_status::Status panelStatus;
              Server *webServer = &server, *dnsServer = nullptr;
              WebServerActivityState state = WebServerActivityState::SERVER_RUNNING;
              bool isApMode = false, leaveRequested = false;
              std::atomic<bool> wifiRepaintPending{{false}}, transferBusy{{false}};
              unsigned long firstDisconnectAt = 0, lastHandleClientTime = 0, WIFI_ABANDON_MS = 300000;
              int consecutiveDisconnects = 0, lastWifiBars = 0, paints = 0;
              void requestUpdate() {{ ++paints; }}
              void onGoHome() {{ state = WebServerActivityState::SHUTTING_DOWN; }}
              void loop();
            }};
            {bars}
            {loop}
            int main() {{
              CrossPointWebServerActivity a;
              server.duringPoll = &a.transferBusy;
              a.loop();
              assert(a.paints == 0 && a.lastWifiBars == 4);
              now += 2100;
              WiFi.connection = WL_DISCONNECTED;
              a.loop();
              assert(a.consecutiveDisconnects == 1 && !a.paints);
              now += 2100;
              WiFi.connection = WL_CONNECTED;
              WiFi.dbm = -72;
              a.loop();
              assert(!a.paints && !a.consecutiveDisconnects && a.lastWifiBars == 2);
              halLid.closed = false;
              a.loop();
              a.loop();
              assert(a.paints == 1 && server.polls == 5);
              now += 2100;
              WiFi.dbm = -50;
              a.loop();
              assert(a.paints == 2);
              server.busy = true;
              server.result = TransferResult::Uploaded;
              a.loop();
              assert(a.paints == 2);
              server.busy = false;
              halLid.closed = true;
              a.loop();
              assert(a.paints == 2);
              halLid.closed = false;
              a.loop();
              a.loop();
              assert(a.paints == 3 && a.panelStatus.result == TransferResult::Uploaded);
              halLid.closed = true;
              WiFi.connection = WL_DISCONNECTED;
              now += 2100;
              a.loop();
              now += 300001;
              a.loop();
              assert(a.paints == 3 && a.state == WebServerActivityState::SHUTTING_DOWN);
            }}
        """)

    def test_server_returns_to_fast_polling_for_transfers(self):
        poll = method("network/CrossPointWebServer.cpp", "bool CrossPointWebServer::needsFastPolling()")
        self.check_cpp(f"""
            #include <cstdint>
            bool wsUploadInProgress = false;
            struct CrossPointWebServer {{
              bool running = true;
              uint32_t idle = 10000;
              uint32_t msSinceClientActivity(bool polls) const {{ return polls ? 0 : idle; }}
              bool needsFastPolling() const;
            }};
            {poll}
            int main() {{
              CrossPointWebServer server;
              if (server.needsFastPolling()) return 1;
              server.idle = 10;
              if (!server.needsFastPolling()) return 2;
              server.idle = 10000;
              wsUploadInProgress = true;
              if (!server.needsFastPolling()) return 3;
              server.running = false;
              return server.needsFastPolling();
            }}
        """)

    def test_prepare_book_before_join_and_skip_invalid_book(self):
        sync = method("main.cpp", "static void syncBookOnSleep(")
        self.check_cpp(f"""
            #define LOG_INF(...)
            void resetTaskWatchdogIfSubscribed() {{}}
            int renderer;
            struct RenderLock {{}};
            struct GfxRenderer {{ struct FrameBufferLoan {{ FrameBufferLoan(int) {{}} }}; }};
            int calls = 0;
            bool valid = false;
            bool connected = false;
            namespace syncEngine {{
              bool sleepSyncPending() {{ return true; }}
              bool prepareSleepSync() {{ calls = calls * 10 + 1; return valid; }}
              void syncOnSleep() {{ calls = calls * 10 + 3; }}
            }}
            bool joinWifiForSleep(bool) {{ calls = calls * 10 + 2; return connected; }}
            {sync}
            int main() {{
              syncBookOnSleep(false);
              if (calls) return 1;
              syncBookOnSleep(true);
              if (calls != 1) return 2;
              calls = 0;
              valid = true;
              syncBookOnSleep(true);
              if (calls != 12) return 3;
              calls = 0;
              connected = true;
              syncBookOnSleep(true);
              return calls != 123;
            }}
        """)

    def test_settings_only_run_fast_during_work(self):
        for name, states, work in (("ClockSync", "SYNCING, SUCCESS, FAILED, NO_WIFI", "SYNCING"),
                                   ("ClearCache", "WARNING, CLEARING, SUCCESS, FAILED", "CLEARING")):
            with self.subTest(activity=name):
                hint = method(f"activities/settings/{name}Activity.h", "bool skipLoopDelay()")
                self.check_cpp(f"""
                    enum State {{ {states} }} state;
                    {hint}
                    int main() {{
                      for (int i = 0; i < 4; ++i) {{
                        state = State(i);
                        if (skipLoopDelay() != (state == {work})) return 1;
                      }}
                    }}
                """)


if __name__ == "__main__":
    unittest.main()
