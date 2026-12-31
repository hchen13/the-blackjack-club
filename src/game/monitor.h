#pragma once
#include "activity.h"
#include "bindings.h"
#include "performance.h"
#include "cash/wallet.h"
#include "skip/table_skip.h"
#include "portraits/card_portraits.h"

namespace bj {

class Runtime {
public:
    explicit Runtime(unsigned seed) : table_(seed) {}
    void Run(const std::filesystem::path& home);
    void Unbind();
    static Runtime* instance;

private:
    static void OnWait(void* context);
    static void OnControl(void* context);
    static void OnMessage(void* context);
    static void OnDebit(void* context);
    static void OnCash(void* context);
    static void OnEvent(void* context);
    static void OnData(void* context);
    static void OnPhotoClone(void* context);
    static void OnPhotoRender(void* context);
    static void OnPhotoSave(void* context);
    static void OnPhotoRead(void* context);
    void MonitorPortraits(bool running);
    bool CaptureTable();
    void Monitor();
    void Tick(Thread live);
    void EndTable();
    void Drain();
    void Report();
    bool Bind();

    Config config_;
    Files files_;
    Performance perf_;
    Activities activities_;
    Bindings bindings_;
    TableSkip skip_;
    CardPortraits portraits_;
    bool poker_{}, legacyCamera_{}, posters_{}, ownsCamera_{}, cameraReported_{};
    Table table_;
    cash::Wallets wallets_;
    Thread session_;
    bool bound_{}, cashEnabled_{}, reported_{}, events_{};
    int phase_{-1}, step_{-1}, debited_{}, before_{-1}, after_{-1};
    int lastActor_{-1}, toast_{-1}, lastChoice_{-1}, lastMotion_{-1};
    unsigned rejected_{}, posted_{}, failed_{}, received_{};
    unsigned hand_{};
    int lastCommand_{-1};
    unsigned long long nextPoll_{}, nextPrune_{}, nextError_{}, nextFlush_{};
};

} // namespace bj
