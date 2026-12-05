// Save compatibility: every committed save fixture loads to the same state it
// loaded to before the save container moved to Strata's modules/blobsave
// (Strata#130), re-encodes to the same bytes, and a damaged save is refused
// with the same message. The expected values below were taken from main at
// ea8e3f3, before the move, by this same test; it passes unchanged on both.
//
// Every *.save in tests/fixtures must have a line here, so a new fixture is
// checked from the day it is committed. A line is never edited: a save that
// loads differently is a player's save that changed.
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <vector>

#include "check.h"
#include "save/save.h"
#include "save/sha256.h"
#include "sim/autopilot.h"
#include "sim/world.h"

using namespace familiar;
namespace fs = std::filesystem;

namespace {

struct Expect {
    const char* file;
    uint64_t fingerprint;  // fingerprint(World) as decoded
    const char* reencoded; // SHA-256 of encodeSave(decoded)
};

const Expect kFixtures[] = {
    {"v1-bright-asking.save", 0x8cf6939204f98bd9ull, "407208c9d2d222136eda8722cb68e8d3ab9616eea213feb72c607716d5bb1631"},
    {"v1-home.save", 0xf497318f20f51877ull, "ae3531fdd7275d1a302514c828d5dab31cad1c53c71c99b6c557d1652ae3172e"},
    {"v2-bright-asking.save", 0x8cf6939204f98bd9ull, "407208c9d2d222136eda8722cb68e8d3ab9616eea213feb72c607716d5bb1631"},
    {"v2-cat-bag-down.save", 0xecfac92cb64afe5dull, "2e4a17a9da115934aeb4841a736fd28d7624218e5df68ca6623b7723d2f36839"},
    {"v2-home.save", 0xf497318f20f51877ull, "ae3531fdd7275d1a302514c828d5dab31cad1c53c71c99b6c557d1652ae3172e"},
    {"v3-bright-asking.save", 0x8cf6939204f98bd9ull, "407208c9d2d222136eda8722cb68e8d3ab9616eea213feb72c607716d5bb1631"},
    {"v3-cat-bag-down.save", 0xecfac92cb64afe5dull, "2e4a17a9da115934aeb4841a736fd28d7624218e5df68ca6623b7723d2f36839"},
    {"v3-home.save", 0xf497318f20f51877ull, "ae3531fdd7275d1a302514c828d5dab31cad1c53c71c99b6c557d1652ae3172e"},
    {"v3-witchcraft.save", 0x05c16a78056d7a67ull, "c4dbe9378367637085a526a8e29123254622e82ed78556fae2bc9d0eb6771fdc"},
};

// SHA-256 of encodeSave() of the autopilot's world after this many ticks:
// what a new save is written as.
struct Written {
    int64_t ticks;
    const char* digest;
};
const Written kWritten[] = {
    {0, "1d2589d10f53c43a27c0c676c8625642c11310d3169fbb4556138cad4dfd1432"},
    {1000, "c929c78fb17891d55edb4fc95311a8b29ef5e081651a235040c2d17a3422a606"},
    {20000, "156594244e7d35423e9c03dae0eb290006e93b0e0232d8180765acfacb38e965"},
};

// The reason a damaged copy of the first fixture is refused.
struct Refusal {
    const char* damage;
    const char* why;
};
const Refusal kRefusals[] = {
    {"empty", "not a Familiar save"},
    {"magic", "not a Familiar save"},
    {"newer-version", "the save is damaged (its checksum does not match)"},
    {"truncated", "the save is truncated or has extra bytes"},
    {"extra-byte", "the save is truncated or has extra bytes"},
    {"payload-bit", "the save is damaged (its checksum does not match)"},
    {"digest-bit", "the save is damaged (its checksum does not match)"},
};

std::vector<uint8_t> readAll(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}

void writeAll(const std::string& path, const std::vector<uint8_t>& bytes) {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    f.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

std::string hexOf(const std::vector<uint8_t>& b) { return toHex(sha256(b.data(), b.size())); }

std::vector<uint8_t> damaged(std::vector<uint8_t> b, const std::string& how) {
    if (how == "empty") return {};
    if (how == "magic") b[0] ^= 0x20;
    if (how == "newer-version") b[8] = 99;
    if (how == "truncated") b.pop_back();
    if (how == "extra-byte") b.push_back(0);
    if (how == "payload-bit") b[20] ^= 0x01;
    if (how == "digest-bit") b[b.size() - 1] ^= 0x80;
    return b;
}

World played(int64_t ticks) {
    World w = newWorld(1);
    for (int64_t t = 0; t < ticks; ++t) tick(w, autopilot(w));
    return w;
}

}  // namespace

int main(int argc, char** argv) {
    const fs::path out = fs::path(argc > 1 ? argv[1] : ".") / "test_save_compat_slots";
    std::error_code ec;
    fs::remove_all(out, ec);
    fs::create_directories(out, ec);
    const std::string dir = FAMILIAR_FIXTURES;

    // Every committed fixture has an expectation, and every expectation a file.
    std::set<std::string> listed, present;
    for (const Expect& e : kFixtures) listed.insert(e.file);
    for (const auto& entry : fs::directory_iterator(dir))
        if (entry.path().extension() == ".save") present.insert(entry.path().filename().string());
    CHECK(!present.empty());
    CHECK(listed == present);
    for (const std::string& f : present)
        if (!listed.count(f)) std::printf("no expectation for fixture %s\n", f.c_str());

    for (const Expect& e : kFixtures) {
        const std::string path = dir + "/" + e.file;
        World w;
        std::string why;
        const bool ok = decodeSave(readAll(path), w, &why);
        CHECK(ok);
        if (!ok) {
            std::printf("%s refused: %s\n", e.file, why.c_str());
            continue;
        }
        const std::string re = hexOf(encodeSave(w));
        CHECK(fingerprint(w) == e.fingerprint);
        CHECK(re == e.reencoded);
        if (fingerprint(w) != e.fingerprint || re != e.reencoded)
            std::printf("    {\"%s\", 0x%016llxull, \"%s\"},\n", e.file,
                        static_cast<unsigned long long>(fingerprint(w)), re.c_str());

        // Through the slot, as the game loads it: as the current save, and as
        // the previous save behind a damaged current one.
        const std::string slot = (out / e.file).string();
        fs::create_directories(slot, ec);
        writeAll(savePath(slot), readAll(path));
        World loaded;
        LoadResult r = loadSave(slot, loaded);
        CHECK(r.ok && !r.fromPrevious && fingerprint(loaded) == e.fingerprint);
        CHECK(r.message == "Loaded your save.");
        writeAll(previousSavePath(slot), readAll(path));
        writeAll(savePath(slot), damaged(readAll(path), "payload-bit"));
        World fallback;
        r = loadSave(slot, fallback);
        CHECK(r.ok && r.fromPrevious && fingerprint(fallback) == e.fingerprint);
        CHECK(r.message.rfind("Your latest save was refused (", 0) == 0);
    }

    for (const Written& t : kWritten) {
        const std::string d = hexOf(encodeSave(played(t.ticks)));
        CHECK(d == t.digest);
        if (d != t.digest) std::printf("    {%lld, \"%s\"},\n", static_cast<long long>(t.ticks), d.c_str());
    }

    const std::vector<uint8_t> first = readAll(dir + "/" + kFixtures[0].file);
    for (const Refusal& r : kRefusals) {
        World w;
        std::string why;
        CHECK(!decodeSave(damaged(first, r.damage), w, &why));
        CHECK(why == r.why);
        if (why != r.why) std::printf("    {\"%s\", \"%s\"},\n", r.damage, why.c_str());
    }

    TEST_MAIN_END();
}
