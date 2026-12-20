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
            subprocess.run(["c++", "-std=c++17", "-x", "c++", "-", "-o", binary],
                           input=code, text=True, check=True)
            subprocess.run([binary], check=True)

    def test_idle_grace_starts_after_long_download_and_excludes_polls(self):
        callback = method("network/CrossPointWebServer.cpp",
                          "server->addMiddleware([this](WebServer& s, Middleware::Callback next)")
        self.check_cpp(f"""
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
              unsigned lastClientActivityAt = 0, lastClientRequestAt = 0;
              void install(WebServer* server) {{ {callback}); }}
            }};
            int main() {{
              WebServer server;
              Test test;
              test.install(&server);
              if (!server.handler(server, [] {{ now += 181000; return true; }})) return 1;
              if (test.lastClientRequestAt != now || test.lastClientActivityAt != now) return 2;
              server.verb = HTTP_HEAD;
              ++now;
              if (server.handler(server, [] {{ return false; }})) return 3;
              return test.lastClientRequestAt == now || test.lastClientActivityAt != now;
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
