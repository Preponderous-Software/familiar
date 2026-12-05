#include "save/save.h"

#include <array>
#include <cmath>

#include "strata/blobsave/bytes.hpp"
#include "strata/blobsave/container.hpp"
#include "strata/blobsave/slot.hpp"
#include "sim/cat.h"
#include "sim/notebook.h"

namespace blobsave = strata::blobsave;

namespace familiar {

namespace {

// Kindling's container (strata::blobsave), with the checksum over the magic,
// version and length as well as the payload, so a damaged version or length
// is caught before either is trusted.
const blobsave::Format kFormat{{'F', 'A', 'M', 'I', 'L', 'I', 'A', 'R'}, 1, kSaveVersion,
                               blobsave::Checksum::HeaderAndPayload};

// A reminder for whoever grows the World: every field the rules keep must be
// in the save (Fields::world below), behind a new kSaveVersion, with a test
// that a save from the version before still loads (tests/test_saves.cpp).
// When the World changes size this stops the build; update the size here
// once the save carries the new fields.
static_assert(sizeof(World) == 176, "World changed: add its new fields to the save (src/save/save.cpp), bump kSaveVersion");

// Writes little-endian (strata::blobsave), and arrays with their length.
struct ByteWriter : blobsave::Writer {
    using blobsave::Writer::value;
    // An array: its length, then its elements.
    template <class T, size_t N>
    void array(std::array<T, N>& a) {
        raw(N, 4);
        for (T& x : a) value(x);
    }
};

// Reads little-endian, refusing to read past the end (strata::blobsave).
struct ByteReader : blobsave::Reader {
    using blobsave::Reader::Reader;
    using blobsave::Reader::value;
    // An array saved with its length: a shorter one (from a town with fewer
    // gates or houses) leaves the rest at their defaults; a longer one is
    // refused, because this game has nowhere to keep it.
    template <class T, size_t N>
    void array(std::array<T, N>& a) {
        const uint64_t len = raw(4);
        if (len > N) {
            ok = false;
            return;
        }
        for (size_t i = 0; i < len && ok; ++i) value(a[i]);
    }
};

// One description of the save's fields, used both ways. `version` is the
// format being read; writing is always kSaveVersion. New fields go at the end,
// behind `if (version < N) return;`.
template <class IO>
struct Fields {
    IO& io;
    uint32_t version = kSaveVersion;

    template <class T>
    void v(T& x) { io.value(x); }
    void world(World& w) {
        v(w.seed);
        v(w.tick);
        v(w.player.x);
        v(w.player.z);
        v(w.player.feet);
        v(w.player.yaw);
        v(w.player.pitch);
        v(w.form);
        io.array(w.gateOpen);
        v(w.candy);
        io.array(w.knocked);
        v(w.answered);
        v(w.answeredTick);
        v(w.answer);
        v(w.asking);
        v(w.jokes);
        v(w.costume);
        if (version < 2) return;  // a format 1 save was made before the cat could drop the bag
        v(w.bagDown);
        v(w.bag.x);
        v(w.bag.y);
        v(w.bag.z);
        v(w.spiritsSeen);
        if (version < 3) return;  // a format 2 save was made before the witchcraft
        io.array(w.lit);
        v(w.apples);
        v(w.rosemary);
        v(w.cinnamon);
        v(w.stirs);
        v(w.cider);
        v(w.offered);
        v(w.smoke);
        v(w.smokeX);
        v(w.smokeZ);
        v(w.homeTick);
        v(w.pages);
        v(w.secrets);
        v(w.deed);
        v(w.deedArg);
        v(w.deedTick);
    }
};

// What a decoded world must look like before the rules may run on it. Only
// what can never happen is refused: a good save is never turned away for
// being unusual.
bool plausible(const World& w, std::string* error) {
    auto fail = [error](const char* why) {
        if (error) *error = why;
        return false;
    };
    const float floats[] = {w.player.x, w.player.z, w.player.feet, w.player.yaw, w.player.pitch, w.bag.x, w.bag.y, w.bag.z, w.smokeX, w.smokeZ};
    for (float f : floats)
        if (!std::isfinite(f)) return fail("a number in the save is not finite");
    if (std::fabs(w.player.x) > town::kWalkLimit + 1 || std::fabs(w.player.z) > town::kWalkLimit + 1)
        return fail("the player is outside the town");
    if (w.player.feet < -10 || w.player.feet > 100) return fail("the player is in the sky");
    if (std::fabs(w.player.pitch) > 2) return fail("the player is looking somewhere impossible");
    if (w.tick < 0) return fail("the clock is impossible");
    const int form = static_cast<int>(w.form);
    if (form < 0 || form > static_cast<int>(Form::Cat)) return fail("an unknown form");
    const int costume = static_cast<int>(w.costume);
    if (costume < 0 || costume > static_cast<int>(Costume::Witch)) return fail("an unknown costume");
    const int answer = static_cast<int>(w.answer);
    if (answer < 0 || answer > static_cast<int>(Answer::Kitty)) return fail("an unknown answer at a door");
    if (w.answered < -1 || w.answered >= town::HouseCount) return fail("a door answered at a house that is not there");
    if (w.asking < -1 || w.asking >= town::HouseCount) return fail("a trick asked for at a house that is not there");
    if (w.answeredTick < -1 || w.answeredTick > w.tick) return fail("a door answered at an impossible time");
    if (w.candy < 0 || w.jokes < 0) return fail("a count below zero");
    if (std::fabs(w.bag.x) > town::kWalkLimit + 1 || std::fabs(w.bag.z) > town::kWalkLimit + 1 || w.bag.y < -10 || w.bag.y > 100)
        return fail("the candy bag is outside the town");
    if ((w.spiritsSeen >> SpiritCount) != 0) return fail("a spirit seen that is not out tonight");
    if (w.apples < 0 || w.stirs < 0) return fail("a count below zero");
    const int smoke = static_cast<int>(w.smoke);
    if (smoke < 0 || smoke > static_cast<int>(SmokeState::Home)) return fail("Smoke is somewhere unknown");
    if (std::fabs(w.smokeX) > town::kWalkLimit + 1 || std::fabs(w.smokeZ) > town::kWalkLimit + 1)
        return fail("Smoke is outside the town");
    if (w.homeTick < -1 || w.homeTick > w.tick) return fail("Smoke went home at an impossible time");
    if ((w.pages >> PageCount) != 0) return fail("a notebook page that does not exist");
    if ((w.secrets >> SecretCount) != 0) return fail("a secret that does not exist");
    const int deed = static_cast<int>(w.deed);
    if (deed < 0 || deed > static_cast<int>(Deed::Home)) return fail("an unknown deed");
    if (w.deedTick < -1 || w.deedTick > w.tick) return fail("a deed done at an impossible time");
    return true;
}

blobsave::SlotFiles slotFiles(const std::string& slot) { return blobsave::slotFiles(slot, "familiar.save"); }

}  // namespace

std::vector<uint8_t> encodeSave(const World& w) {
    ByteWriter payload;
    Fields<ByteWriter> fields{payload};
    World copy = w;  // the ByteWriter only reads, but Fields takes the World by reference
    fields.world(copy);
    return blobsave::seal(kFormat, payload.out);
}

bool decodeSave(const std::vector<uint8_t>& bytes, World& out, std::string* error) {
    auto fail = [error](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    // The checksum is checked before the version is trusted. Older formats
    // still load: each later version only adds fields.
    const blobsave::Opened file = blobsave::open(kFormat, bytes);
    switch (file.status) {
        case blobsave::Status::Ok: break;
        case blobsave::Status::NotThisFormat: return fail("not a Familiar save");
        case blobsave::Status::WrongLength: return fail("the save is truncated or has extra bytes");
        case blobsave::Status::Damaged: return fail("the save is damaged (its checksum does not match)");
        case blobsave::Status::UnknownVersion:
            return fail("saved by a different version of Familiar (format " + std::to_string(file.version) + ")");
    }

    ByteReader r(file.payload, file.size);
    Fields<ByteReader> fields{r, file.version};
    // Fields an older format lacks keep a new night's defaults (Smoke under
    // the old oak, for one); everything the format has is read over them.
    World w = newWorld(0);
    fields.world(w);
    if (!r.done()) return fail("the save's contents do not parse");
    // Migration: a save from before the notebook (format 3) gets the pages its
    // night has already earned (a joke told, a porch knocked at), as the next
    // tick would give them; the rules derive them from the World alone.
    if (file.version < 3) notebookTick(w);
    if (!plausible(w, error)) return false;
    out = w;
    return true;
}

std::string savePath(const std::string& slot) { return slotFiles(slot).current; }
std::string previousSavePath(const std::string& slot) { return slotFiles(slot).previous; }

bool writeSave(const std::string& slot, const World& w, std::string* error) {
    const auto accepts = [](const std::vector<uint8_t>& bytes, std::string* why) {
        World check;
        return decodeSave(bytes, check, why);
    };
    // Never write a save this game could not read back; check what reached the
    // disk before it replaces anything; keep what was there as the previous
    // save. A damaged save never replaces a good previous one: it is set aside
    // as familiar.save.damaged instead (never deleted, in case it can be mended).
    blobsave::WritePolicy policy;
    policy.checkBeforeWrite = true;
    policy.readBack = true;
    policy.keepDamaged = true;
    return blobsave::writeSlot(slotFiles(slot), encodeSave(w), accepts, policy, error);
}

LoadResult loadSave(const std::string& slot, World& out) {
    const blobsave::LoadResult r = blobsave::loadSlot(
        slotFiles(slot), [&out](const std::vector<uint8_t>& bytes, std::string* why) { return decodeSave(bytes, out, why); });
    LoadResult result;
    result.ok = r.ok;
    result.fromPrevious = r.fromPrevious;
    result.message = r.message;
    return result;
}

bool hasSave(const std::string& slot) { return blobsave::hasSlot(slotFiles(slot)); }

std::string defaultSlot() { return blobsave::defaultSlotDir("Familiar", "familiar"); }

}  // namespace familiar
