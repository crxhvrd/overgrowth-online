//-----------------------------------------------------------------------------
//           Name: test_bridge.h
//      Developer: Overgrowth Online (crxhvrd)
//    Description: Localhost JSON-lines command server for automated tests,
//                 started with --test-bridge <port>. A socket thread only
//                 queues lines; every command runs on the main thread, once
//                 per frame, from the top of the main loop (no script is
//                 running there, so Execute and the online locks are safe).
//        License: Apache-2.0, like the rest of the engine (see LICENSE)
//-----------------------------------------------------------------------------
#pragma once

#include <atomic>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

class Engine;
class ASContext;
struct TestWait;
struct TestMotion;

// The test bridge's mouse, for ImGui (it only follows the real one, and only with the focus)
struct TestMouse {
    bool on = false;
    bool down[3] = {false, false, false};
    float x = 0.0f, y = 0.0f;
};
extern TestMouse g_test_mouse;

// While a bridge runs, every script has TestResult(value): what "eval" answers with
void TestBridgeAttach(ASContext* context);

namespace Json {
class Value;
}

class TestBridge {
   public:
    static TestBridge* Instance();
    TestBridge();
    ~TestBridge();

    bool Start(int port);
    void Stop();
    bool Running() const { return running_; }

    // Main thread, once per frame, before Engine::Update
    void Pump(Engine* engine);

    // Level messages seen here (main thread; kept while a test asks for them)
    void NoteLevelMessage(const std::string& msg);
    void NoteFrame();  // main thread, a frame drawn (Graphics::SwapToScreen)
    std::deque<std::string> level_messages_;

   private:
    void ThreadMain();
    std::string Handle(const std::string& line, Engine* engine);
    // test_bridge_tools.cpp
    bool DispatchTools(const std::string& cmd, const Json::Value& req, Json::Value& out, Engine* engine);  // false: not one of them
    void PumpTools(Engine* engine);                    // the answers that waited, the camera's path, the mouse
    bool Defer(Json::Value& out, double timeout_s);    // the command just run answers later
    bool Ready(TestWait& wait);
    void ReleaseView();
    void Dispatch(const std::string& cmd, const Json::Value& req, Json::Value& out, Engine* engine);

    std::thread thread_;
    std::atomic<bool> running_{false};
    std::mutex lock_;
    std::deque<std::string> incoming_;
    std::deque<std::string> outgoing_;
    int port_ = 0;
    uint64_t frame_ = 0, drawn_ = 0;
    std::unique_ptr<TestMotion> motion_;
    float walk_start_ = 0.0f, walk_origin_ = 0.0f, walk_target_ = 0.0f;
    float next_burst_ = 0.0f, next_drop_ = 0.0f;
    bool walking_ = false, blood_bursts_ = false, drop_ragdolls_ = false;
};
