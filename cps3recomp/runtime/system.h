// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of cps3recomp (sf3comp).
//
// The whole game machine as the port sees it: the board (machine/machine.h) with its picture drawn and its sound
// mixed each frame, and the players' controls as the buttons the recomp ports share. The port's code (port/, taken
// from cps2recomp) works on this, as cps2recomp's does on its Machine, so that what is shared keeps one shape.
#pragma once

#include "machine.h"
#include "pcm.h"
#include "raster.h"
#include "renderer.h"
#include "romset.h"
#include "soundtrack.h"

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace cps3recomp {

class Archive;

// A player's controls, as bits that are 1 while pressed (cps2recomp's, the same bits)
enum Button : uint16_t {
    kRight = 1 << 0,
    kLeft = 1 << 1,
    kDown = 1 << 2,
    kUp = 1 << 3,
    kPunch1 = 1 << 4, // light, medium, hard
    kPunch2 = 1 << 5,
    kPunch3 = 1 << 6,
    kKick1 = 1 << 7,
    kKick2 = 1 << 8,
    kKick3 = 1 << 9,
    kStart = 1 << 10,
    kCoin = 1 << 11,
    kTag = 1 << 12, // (never on the board's lines: for a game's sources' own use)
};

// The picture's size (the board can also show 496 columns: PictureWidth)
struct Video {
    static constexpr int kWidth = 384, kHeight = 224, kMaxWidth = 624; // (496, the board's wide mode, with widescreen's columns)
};

// The board's settings memory, as the port keeps it in a file
struct Eeprom {
    uint32_t *words = nullptr;
    static constexpr size_t kBytes = 128;
};

class Machine {
public:
    static constexpr int kMaxPlayers = 4; // (the board reads two; the port's tables are cps2recomp's)
    static constexpr double kFramesPerSecond = machine::Machine::kFrameRate;

    explicit Machine(const RomSet &rom);

    void Reset();
    // One frame: the controls given to the board, the board run, the picture drawn (unless `drawing` is off) and
    // the frame's sound added to `audio`
    void RunFrame();
    bool drawing = true;
    // The last picture shown again in place of this frame's (set before each frame; for a frame whose picture would
    // be wrong, as the first after a machine is swapped for another)
    bool holdPicture = false;
    // The picture drawn by the board model's renderer (renderer.cpp, the port's --board) instead of from the native
    // video interface by the native rasteriser (the default: the same pixels, checknative.sh)
    bool boardPicture = false;

    // The picture (drawn on the CPU when first asked for, if the frame was made for the GPU: gpuPicture). Asked for to
    // change it (the game's sources drawing on it), the GPU's is then not what is shown: GpuFrame is none
    const uint32_t *Picture() const {
        MakePicture();
        return m_picture.data();
    }
    uint32_t *Picture() {
        MakePicture();
        m_gpuReady = false;
        return m_picture.data();
    }
    // Set before each frame by the port, when the picture is to be drawn by the GPU from the native interface if it can
    // be (port/present.h, ShowNative): a frame drawn the plain way, with the interface in step with the board
    // (machine::Machine::NativeInSync), is then made ready for the GPU (native::BuildFrame) instead of drawn on the CPU,
    // which draws it only if asked for it (Picture). The picture is the same either way (checknative.sh)
    bool gpuPicture = false;
    // The last frame made ready for the GPU (none: it was drawn on the CPU, or its picture changed since)
    const native::Frame *GpuFrame() const {
        return m_gpuReady ? &m_gpuFrame : nullptr;
    }
    // ... and what the GPU draws it from, as it was at that frame's end (the colours, the textures and the text layer's
    // memory: kept apart from the machine's, which run-ahead and rollback put back after the frame shown was run)
    const native::Video &GpuVideo() const {
        return m_gpuVideo;
    }
    const uint8_t *GpuText() const {
        return m_gpuText.data();
    }
    // The scene export's (port/scene.h): the frame the picture shown was drawn from, made ready as one frame of one or two
    // producers (native::Frame), with the interface and text layer memory it was drawn from and the rasteriser that drew
    // it (its settings: text, backdrop); the picture made first if it was owed. False when the picture was not drawn so:
    // by the board's renderer (--board), or made of more than one picture (a stage fading or sliding in, the ring out's
    // way down, a stage alone or darkened, the second pass of objects put in front)
    struct ShownParts {
        const native::Frame *frame = nullptr;
        const native::Video *video = nullptr;
        const uint8_t *ss = nullptr;
        const native::Rasteriser *raster = nullptr;
    };
    bool ShownFrame(ShownParts &parts) const;
    int PictureWidth() const {
        return m_width;
    }
    // Widescreen: columns the picture gets on each side (0: the board's)
    void SetWideMargin(int margin) {
        if (margin != m_renderer.margin) {
            MakePicture(); // (the frame's picture as it was made)
            m_gpuReady = false;
        }
        m_renderer.margin = margin;
    }
    // ... and whether those columns are filled where a stage's layer ends within them (native::SetFillEnds)
    void SetWideFill(bool on);
    // For a wide picture played as on the board (the game's camera unchanged): how far the world is drawn from centred,
    // asked as each picture is drawn (Renderer::shift; none: 0)
    int (*worldShiftNow)() = nullptr;
    int WideMargin() const {
        return m_renderer.margin;
    }
    // The sound made since the port last took it: 16-bit stereo, left first, at Pcm::kRate
    std::vector<int16_t> audio;
    // Whose mixer is heard: the native mixer, from the voices the game's sound driver hands over (the default), or the
    // board model's (pcm.cpp, from the sound chip's registers: --board; and when no hand-over can run, with the
    // interpreter alone). The native check runs both and compares them. Set before the first frame.
    void SetBoardSound(bool board);
    bool BoardSound() const {
        return m_boardSound;
    }
    static constexpr double kSampleRate = Pcm::kRate;

    uint16_t players[kMaxPlayers] = {};
    bool serviceButton = false, testSwitch = false;
    Eeprom eeprom;
    uint64_t frame = 0;

    machine::Machine board;
    uint8_t *ram() {
        return board.mainRam;
    }

    // The custom soundtrack's place in the game's music (soundtrack.h): kept with save states
    Soundtrack soundtrack;

    void Serialize(Archive &ar);

    // A second board whose picture is the stage (the definitive version's stages from the other games): its picture is
    // drawn with only its objects that `stageObject` says are the stage, and this board's other objects over it. It is
    // stepped by StepStage, once a shown frame (not run-ahead's or rollback's frames: it is scenery, outside the save
    // state), with `beforeStage` from the game's sources first (its camera, keeping it in its fight)
    void SetStageBoard(std::unique_ptr<RomSet> set);
    // The stage board as it is now (its machine and its sound), kept to come back to, and put back (a stage reached once
    // is there again at once)
    void KeepStage(std::vector<uint8_t> &data);
    // The stage board run `frames` frames, unheard and unseen (beforeStage before each)
    void RunStageQuiet(int frames);
    // The stage board's picture darkened by so much of 256 before this board's is put over it (a fade between stages)
    int stageDarken = 0;
    void RestoreStage(const std::vector<uint8_t> &data);
    machine::Machine *StageBoard() {
        return m_stage.get();
    }
    void StepStage();
    // A second stage board of the same set beside the first (the modes' stages scrolling by: the next one coming in from
    // the right), stepped with it (beforeSecondStage first). With `stageSlide` columns the picture is the first's
    // moved left by as many and the second's left edge in the columns freed; its sound is `secondStageGain` of 256 of
    // the two. Swapped, the second is the first (and the first the second, to be made the next one again).
    void SetSecondStageBoard(bool on);
    machine::Machine *SecondStageBoard() {
        return m_stage2.get();
    }
    void KeepSecondStage(std::vector<uint8_t> &data);
    void RestoreSecondStage(const std::vector<uint8_t> &data);
    void SwapStageBoards();
    int stageSlide = 0;
    // ... or with `stageBlend` (of 256) the second's picture over the first's by so much (one stage fading into another)
    int stageBlend = 0;
    int secondStageGain = 0;
    void (*beforeSecondStage)(Machine &machine, machine::Machine &stage) = nullptr;
    int (*secondStageFramesNow)() = nullptr; // (how many of its frames the second runs this shown frame; none: one)
    // Which objects make the picture: of the stage board, those that are its stage; of this board, those that are not
    // its own stage
    bool (*stageObject)(const machine::Machine &stage, uint32_t object) = nullptr;
    bool (*ownStageObject)(const machine::Machine &own, uint32_t object) = nullptr;
    // ... the same rules on an object of the native interface (video/native.h: the flattened objects the board's DMA
    // makes), for the native picture of the two producers' layers
    bool (*nativeStageObject)(const native::Object &object) = nullptr;
    bool (*nativeOwnStageObject)(const native::Object &object) = nullptr;
    bool (*composeNow)() = nullptr; // (none: whenever there is a stage board)
    // The frontmost priority of this board's fighters (native::ListHead::priority: lower is drawn later; 0, none): the
    // stage board's stage objects of a lower priority are drawn over this board's layers but those of a lower priority
    // again (its stage's pieces in front of the fighters, as its own game draws them: native::Frame::front), in every
    // composition but the modes' stages fading or scrolling in (none: the stage all under)
    int (*frontPriority)(const machine::Machine &own) = nullptr;
    // The stage board's sound mixed into this board's (its music, in the definitive version's stages): set by the
    // game's sources when it is wanted
    bool stageSound = false;
    // The ring out's way down (battle.cpp): with `dropRaise` (0 or more) the picture is `dropOld` (the old stage alone, as
    // wide) gone up and out but for its bottom `dropRaise` rows, at the top, and this board's stage under them from its
    // top, its other objects drawn as many rows lower (the camera held that far above this stage, the old one above it)
    int dropRaise = -1;
    std::vector<uint32_t> dropOld;
    // ... and the objects `dropLifted` says yes to (the winner's, falling) drawn `dropLift` rows higher than the others
    bool (*dropLifted)(const machine::Machine &board, uint32_t object) = nullptr;
    int dropLift = 0;
    // This board's stage alone, as the picture would have it now (its own stage objects, no text layer)
    void DrawStageOnly(std::vector<uint32_t> &pixels);
    // Only the stage in the picture (a stage viewer): this board's own stage objects (ownStageObject), no text layer;
    // with a stage board composed, its stage alone
    bool onlyStage = false;
    // No panel: the text layer, where the games draw their bars, clock and messages, left out of the picture
    bool hidePanel = false;
    // Where nothing is drawn, this colour (Renderer::backdrop: 0x01BBGGRR, 0 the board's)
    uint32_t backdrop = 0;
    // Objects left out of the picture (a model viewer: the other fighter), as the game's sources say (none: all drawn)
    bool (*hideObject)(const machine::Machine &board, uint32_t object) = nullptr;
    // Some objects by themselves (a model viewer's character), drawn over `backdrop` (as above), no text layer
    void DrawObjectsOnly(bool (*object)(const machine::Machine &board, uint32_t object), uint32_t over, std::vector<uint32_t> &pixels);
    // How many of its frames the stage board runs this shown frame (none: one): more while it is on its way somewhere
    int (*stageFramesNow)() = nullptr;
    void (*beforeStage)(Machine &machine, machine::Machine &stage) = nullptr;

private:
    Renderer m_renderer;
    // (the picture from the native interfaces: the native rasteriser, with the renderers' settings, DrawLayers)
    native::Rasteriser m_shownRaster;
    // (how the picture shown was drawn, for ShownFrame: not as one frame; by m_shownRaster from this board's interface (with
    // a stage board's stage or not); or from the frame made for the GPU with a stage board's stage)
    enum class ShownWay : uint8_t { kOther, kRaster, kGpuGuest } m_shownWay = ShownWay::kOther;
    struct ShownKeep {
        bool (*fn)(void *context, uint16_t group, uint32_t object) = nullptr;
        void *context = nullptr;
    } m_shownKeep;
    bool ShownNative();
    void DrawLayers(bool native, Renderer &r, const machine::Machine &m, std::vector<uint32_t> &pixels, int &width, int &height);
    int Compose(bool native, std::vector<uint32_t> &pixels, int &width, int &height);
    bool SingleFrameWithStage() const;
    // (this frame's front, frontPriority's: 0 when the composition is not the plain one)
    int FrontNow();
    // (whether an object of a board, by its number in its object list, is in front: its native object's priority)
    static bool ObjectInFront(const machine::Machine &m, uint32_t object, int front);
    int m_front = 0; // (the front of the composition being drawn)
    int m_frontPiece = 0; // (... and the stage's frontmost piece in front: native::Frame::frontPiece)
    bool m_bands = false; // (... and whether the stage board's stage has pieces in front)
    void DrawWithStage(std::vector<uint32_t> &pixels, int &width, int &height);
    void DrawStageOnly(bool native, std::vector<uint32_t> &pixels);
    // (the pixel check: the native picture composed again against the board's, CPS3RECOMP_NATIVE_CHECK)
    std::vector<uint32_t> m_nativePicture;
    void ComparePixels(int kind);
    // (the frame made ready for the GPU, gpuPicture: its picture not yet drawn on the CPU)
    native::Frame m_gpuFrame;
    bool m_gpuReady = false;
    native::Video m_gpuVideo;
    std::vector<uint8_t> m_gpuText;
    std::array<uint64_t, native::Textures::kPages> m_gpuPages{};
    uint64_t m_gpuColours = 0;
    void KeepGpuFrame();
    // (a frame with the stage board's stage: its interface as it was at this frame's end, for the GPU and an owed picture)
    native::Video m_gpuGuestVideo;
    std::array<uint64_t, native::Textures::kPages> m_gpuGuestPages{};
    uint64_t m_gpuGuestColours = 0;
    // (which stage board it was kept from: a number made afresh with each board made or swapped in, not its address,
    // which a board made after another can have again, its pages' versions counted again from 0)
    uint64_t m_gpuGuest = 0, m_stageMade = 0;
    void KeepGpuGuest();
    mutable bool m_pictureOwed = false;
    void MakePicture() const;
    void BenchFrame();
    Pcm m_pcm;
    bool m_boardSound = false;
    std::vector<uint32_t> m_picture;
    std::unique_ptr<RomSet> m_stageSet;
    std::unique_ptr<machine::Machine> m_stage;
    Renderer m_stageRenderer;
    std::unique_ptr<Pcm> m_stagePcm;
    std::vector<int16_t> m_stageAudio;
    std::unique_ptr<machine::Machine> m_stage2;
    Renderer m_stage2Renderer;
    std::unique_ptr<Pcm> m_stage2Pcm;
    std::vector<int16_t> m_stage2Audio;
    std::vector<uint32_t> m_stage2Picture;
    int m_width = Video::kWidth, m_height = Video::kHeight;
};

// The checks' and the bench's GPU devices reported on and let go of (before the program ends: not at exit)
void EndNativeGpu();

// A long or a word as the CPU would read it, for a game's sources reading tables in the program SIMMs or the
// cartridge's ROM as well as main RAM (reads with no side effects only: memory, not the board's registers)
uint32_t Peek32(uint32_t address);
uint16_t Peek16(uint32_t address);

} // namespace cps3recomp
