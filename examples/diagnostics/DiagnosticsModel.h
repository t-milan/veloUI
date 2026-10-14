#pragma once

// --- MODEL: Pure domain state, zero UI or SDL knowledge ---
class DiagnosticsModel {
public:
    void recordCheck() { ++checkCount_; }
    int getCheckCount() const { return checkCount_; }

private:
    int checkCount_ = 0;
};
