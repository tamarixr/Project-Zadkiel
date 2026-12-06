#include "../core/live_timing.hpp"
#include "../core/audit_binary.hpp"
#include <iostream>
#include <cstdlib>
#include <filesystem>
#include <vector>
#include <fstream>
using namespace zadkiel;
#define CHECK(x) do { if (!(x)) { std::cerr << __LINE__ << ": " << #x << '\n'; std::exit(1); } } while (false)

int main() {
    CHECK(std::abs(nativePlayerDelta - 0.25f) < 0.000001f);
    CHECK(ordinaryNativePlayerDelta(0.25f));
    CHECK(ordinaryNativePlayerDelta(0.249f));
    CHECK(ordinaryNativePlayerDelta(0.251f));
    CHECK(!ordinaryNativePlayerDelta(commandDeltaSeconds));
    CHECK(!ordinaryNativePlayerDelta(0.f));
    CHECK(!ordinaryNativePlayerDelta(0.125f));
    CHECK(!ordinaryNativePlayerDelta(0.5f));
    CHECK(!ordinaryNativePlayerDelta(std::numeric_limits<float>::quiet_NaN()));
    CHECK(!ordinaryNativePlayerDelta(std::numeric_limits<float>::infinity()));

    CommandClock clock;
    for (unsigned i=0; i<3; ++i) {
        CHECK(!clock.begin(i*2, 1.f/240.f, false, 1.f));
        CHECK(clock.end(i*2+2));
    }
    CHECK(clock.begin(6,1.f/240.f,false,1.f));
    CHECK(clock.end(8));
    CHECK(!clock.begin(8,1.f/480.f,true,1.f));
    CHECK(!clock.end(9));
    CHECK(!clock.begin(10,1.f/240.f,false,1.f));
    CHECK(!clock.end(11));
    clock.reset();
    CHECK(!clock.begin(0,1.f/240.f,false,0.5f));
    CHECK(!clock.end(2));
    for(unsigned i=0;i<3;++i) {
        CHECK(!clock.begin(10+i*2,1.f/240.f,false,1.f));
        CHECK(clock.end(12+i*2));
    }
    CHECK(!clock.begin(200,1.f/240.f,false,1.f));
    CHECK(clock.end(202));

    DelayQueue queue;
    CHECK(queue.push({5,1,true,true}));
    CHECK(queue.push({5,1,false,true}));
    CHECK(queue.push({6,1,true,true}));
    CHECK(!queue.push({4,1,false,true}));
    std::vector<DeferredButton> out;
    auto deliver = [&](auto e){out.push_back(e);};
    CHECK(!queue.hasDue(4) && queue.hasDue(5));
    queue.drain(4,deliver); CHECK(out.empty());
    queue.drain(5,deliver); CHECK(out.size()==2 && out[0].down && !out[1].down);
    queue.drain(6,deliver); CHECK(out.size()==3 && queue.empty());
    for (unsigned i=0;i<64;++i) CHECK(queue.push({7,1,true,true}));
    CHECK(!queue.push({7,1,true,true}));
    queue.clear(); CHECK(queue.empty());
    CHECK(queue.push({8,1,true,true}));
    CHECK(queue.push({8,1,false,true}));
    queue.drain(8, [&](auto){ queue.clear(); });
    CHECK(queue.empty());

    out.clear();
    std::uint64_t playerTick = 100;
    auto raw = playerTick + 1;
    CHECK(queue.push({raw+3,1,true,true,raw,true}));
    CHECK(queue.push({raw+5,1,false,true,raw+2,false}));
    while (playerTick < raw+3) {
        queue.drain(++playerTick,deliver);
        CHECK(out.size() == (playerTick == raw+3 ? 1u : 0u));
    }
    CHECK(out.front().raw == raw && out.front().due == raw+3 && out.front().predicted);
    queue.drain(++playerTick,deliver);
    CHECK(out.size()==1);
    queue.drain(++playerTick,deliver);
    CHECK(out.size()==2 && !out.back().down && queue.empty());

    auto path = std::filesystem::temp_directory_path() / "zadkiel-audit-test.bin";
    {
        AuditWriter writer;
        writer.open(path);
        std::uint64_t record[]{2, 1, 7, 42, 0, 1};
        writer.write(record, true);
        CHECK(std::filesystem::file_size(path) == 8+8+sizeof(record));
        bool rejected = false;
        try { writer.write({}); } catch (std::runtime_error const&) { rejected = true; }
        CHECK(rejected);
    }
    std::ifstream in(path,std::ios::binary);
    char magic[8]{};
    in.read(magic,8);
    CHECK(std::string_view(magic,8)==AuditWriter::magic);
    std::uint64_t size{},type{};
    in.read(reinterpret_cast<char*>(&size),8);
    in.read(reinterpret_cast<char*>(&type),8);
    CHECK(size==6 && type==2);
    in.close();
    std::filesystem::remove(path);
}
