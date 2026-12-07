#include "command_table.h"

#include <cstring>

bool CommandTable::addEntry(const char* name, const char* help, void* owner, Thunk thunk) {
    if (count_ == kMaxCommands || find(name) != nullptr) {
        ++rejected_;
        return false;
    }
    entries_[count_++] = Entry{name, help, owner, thunk};
    return true;
}

CommandTable::DispatchResult CommandTable::dispatch(CommandArgs args, TextOut& out) const {
    if (args.empty()) {
        return DispatchResult::Unknown;
    }
    const Entry* entry = find(args[0]);
    if (entry == nullptr) {
        return DispatchResult::Unknown;
    }
    entry->thunk(entry->owner, args, out);
    return DispatchResult::Done;
}

void CommandTable::printHelp(TextOut& out) const {
    for (std::size_t i = 0; i < count_; ++i) {
        out.printf("%-10s %s\n", entries_[i].name, entries_[i].help);
    }
}

const CommandTable::Entry* CommandTable::find(const char* name) const {
    for (std::size_t i = 0; i < count_; ++i) {
        if (std::strcmp(entries_[i].name, name) == 0) {
            return &entries_[i];
        }
    }
    return nullptr;
}
