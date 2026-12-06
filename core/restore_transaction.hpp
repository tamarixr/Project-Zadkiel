#pragma once
#include <utility>

namespace zadkiel {
enum class RestoreResult {
    committed, previewRestored, rejectedRestored, rollbackFailed
};

template<class Apply, class Validate, class Rollback, class Verify>
RestoreResult restoreTransaction(bool commit, Apply apply, Validate validate,
                                 Rollback rollback, Verify verify) {
    bool accepted = false;
    try {
        accepted = apply() && validate();
    } catch (...) {
        accepted = false;
    }
    if (accepted && commit) return RestoreResult::committed;
    try {
        if (rollback() && verify())
            return accepted ? RestoreResult::previewRestored : RestoreResult::rejectedRestored;
    } catch (...) {
    }
    return RestoreResult::rollbackFailed;
}
}
