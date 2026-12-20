// How long each part of a level load took, in the log: "Load time: <what> <ms>" since the last one noted
#pragma once
#include <Logging/logdata.h>

#include <chrono>

struct LoadTimes {
    std::chrono::steady_clock::time_point start, last;
    static LoadTimes& Get() {
        static LoadTimes times;
        return times;
    }
    void Begin() { start = last = std::chrono::steady_clock::now(); }
    void Note(const char* what) {  // (the loading thread and then the main thread, never both at once)
        const auto now = std::chrono::steady_clock::now();
        LOGI << "Load time: " << what << " " << std::chrono::duration_cast<std::chrono::milliseconds>(now - last).count() << " ms (at " << std::chrono::duration_cast<std::chrono::milliseconds>(now - start).count() << ")" << std::endl;
        last = now;
    }
};
