#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "text_out.h"

// The tokens of one console line; [0] is the command name.
using CommandArgs = std::span<const char* const>;

// Fixed-size table of console commands. Each command is a member function of its owner:
//   table.add<&Owner::method>("name", "help text", owner);
// where method is void(CommandArgs, TextOut&).
class CommandTable {
public:
    static constexpr std::size_t kMaxCommands = 32;

    enum class DispatchResult : uint8_t { Done, Unknown };

    // Returns false (and counts it) if the table is full or the name is already taken.
    template <auto Method, typename Owner>
    bool add(const char* name, const char* help, Owner& owner) {
        return addEntry(name, help, &owner, [](void* self, CommandArgs args, TextOut& out) {
            (static_cast<Owner*>(self)->*Method)(args, out);
        });
    }

    DispatchResult dispatch(CommandArgs args, TextOut& out) const;
    void printHelp(TextOut& out) const;

    uint32_t rejectedCount() const { return rejected_; }

private:
    using Thunk = void (*)(void* owner, CommandArgs args, TextOut& out);

    struct Entry {
        const char* name;
        const char* help;
        void* owner;
        Thunk thunk;
    };

    bool addEntry(const char* name, const char* help, void* owner, Thunk thunk);
    const Entry* find(const char* name) const;

    std::array<Entry, kMaxCommands> entries_{};
    std::size_t count_ = 0;
    uint32_t rejected_ = 0;
};
