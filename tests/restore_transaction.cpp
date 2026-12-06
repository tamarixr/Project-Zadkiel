#include "../core/restore_transaction.hpp"
#include <iostream>
#include <cstdlib>
#include <stdexcept>
using namespace zadkiel;
#define CHECK(x) do { if (!(x)) { std::cerr << __LINE__ << ": " << #x << '\n'; std::exit(1); } } while (false)
int main() {
    int state=1, rollbacks=0;
    auto apply=[&]{state=2;return true;};
    auto validate=[&]{return state==2;};
    auto rollback=[&]{++rollbacks;state=1;return true;};
    auto verify=[&]{return state==1;};
    CHECK(restoreTransaction(false,apply,validate,rollback,verify)==RestoreResult::previewRestored);
    CHECK(state==1 && rollbacks==1);
    CHECK(restoreTransaction(false,apply,[]{return false;},rollback,verify)==RestoreResult::rejectedRestored);
    CHECK(state==1 && rollbacks==2);
    CHECK(restoreTransaction(true,apply,validate,rollback,verify)==RestoreResult::committed);
    CHECK(state==2 && rollbacks==2);
    state=1;
    auto throwing=[&]()->bool{state=9;throw std::runtime_error("partial apply");};
    CHECK(restoreTransaction(true,throwing,validate,rollback,verify)==RestoreResult::rejectedRestored);
    CHECK(state==1 && rollbacks==3);
    CHECK(restoreTransaction(false,apply,validate,[]{return false;},verify)==RestoreResult::rollbackFailed);
    CHECK(restoreTransaction(false,apply,validate,[]{return true;},verify)==RestoreResult::rollbackFailed);
    auto rollbackThrows=[]()->bool{throw std::runtime_error("restore");};
    CHECK(restoreTransaction(false,apply,validate,rollbackThrows,verify)==RestoreResult::rollbackFailed);
    CHECK(restoreTransaction(false,apply,[]{return false;},rollback,[]{return false;})==RestoreResult::rollbackFailed);
}
