#pragma once
#include "core/layout.h"
#include "native_registry.h"
#include "vm_program.h"

#include <string_view>

namespace bj {
using Handler = vm::NativeHandler;

struct Thread {
    std::uintptr_t address{};
    int id{};
    layout::Cells stack{};
    bool Same(Thread other) const {
        return id > 0 && id == other.id && address == other.address && stack.address == other.stack.address;
    }
};

struct Slot {
    Handler* cell{};
    Handler original{}, callback{};
    bool Active() const;
    void Restore();
};

struct Handlers {
    Handler wait{}, message{}, debit{}, balance{}, control{};
    Handler write{}, read{}, male{}, flags{}, looted{};
    Handler eventType{}, eventData{}, playerPed{};
    Handler photoRender{}, photoSave{}, photoRead{}, photoClone{}, removeClone{}, ownsClone{};
    bool CashReady() const { return write && read && male && flags && looted && playerPed; }
};

enum class PhotoRoute : std::size_t { Clone, Render, Save, CameraRead, TableRead };

class Bindings {
public:
    bool Install();
    Thread Current() const;
    Thread Running() const;
    const vm::ScriptProgram* TableProgram() const {
        return OnOwner() && table_ && Program(vm::kBlackjack) == table_ &&
            slots_[0].Active() && slots_[4].Active() ? table_ : nullptr;
    }
    bool OnOwner() const;
    bool AtLoot() const;
    bool BindTable(const Handlers& callbacks);
    bool IdentifyPokerCamera();
    Handler PreviousPhoto(PhotoRoute role, Handler stock) const {
        const auto prior = photos_[static_cast<std::size_t>(role)].original;
        return prior ? prior : stock;
    }
    bool BindPortraits(const Handlers& callbacks);
    bool PortraitsActive() const;
    void ReleasePortraits();
    bool BindEvents(Handler callback);
    bool ArmReader(Handler callback);
    Handler ReleaseReader();
    void ReleaseEvents();
    void Release();
    bool CashReady() const { return natives.CashReady() && slots_[3].Active(); }
    Handlers natives{};
private:
    const vm::ScriptProgram* Program(std::uint32_t hash) const;
    static Thread Inspect(std::uintptr_t thread);
    std::uintptr_t scripts_{}, programs_{}, current_{};
    unsigned long owner_{};
    const vm::ScriptProgram *table_{}, *events_{};
    std::array<Slot, 5> slots_{};
    mutable std::uint16_t tableIndex_{};
    const vm::ScriptProgram *camera_{}, *hud_{};
    Slot PhotoSlot(const vm::ScriptProgram& program, PhotoRoute role, Handler stock, Handler callback) const;
    std::uintptr_t pokerCamera_{};
    std::array<Slot, 5> photos_{};
    Slot eventIndex_{}, reader_{};
    Handler* eventCell_{};
};

} // namespace bj
