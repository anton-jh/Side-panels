#include "raw_chain.h"

bool RawChain::tailOk() const {
    for (std::size_t i = numModules_; i < numBytes(); ++i) {
        if (bytes_[i] != kChainTailValue) {
            return false;
        }
    }
    return true;
}
