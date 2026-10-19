// music.cpp -- Descent's music: its HMP songs on an OPL3, with its own
// instrument banks, mixed under the sound at 48 kHz (Hira-V; not part of
// DXX-Rebirth). Upstream plays HMP through SDL_mixer or Windows' MIDI; here
// songs.cpp calls these instead (marked Hira-V: there).
//
//   - a song: D1X's hmp2mid (common/misc/hmp.cpp) makes a standard MIDI file
//     of it, and libADLMIDI (Descent/adlmidi/) plays that: its sequencer, its
//     MIDI-to-OPL voice allocation, an OPL3 emulator (DOSBox's, at 48 kHz).
//   - the instruments: Descent's own -- melodic.bnk and drum.bnk in the HOG,
//     what its DOS sound driver (HMI's SOS) loaded into the card: AdLib
//     Visual Composer banks of 128 two-operator instruments, a drum's key in
//     its name record. With HMI's volume curve, deep tremolo and vibrato, as
//     libADLMIDI's own import of these banks sets them.
//   - the mix: hirav_music_mix adds a run of 48 kHz stereo frames into the
//     game's mixer (similar/arch/sdl/digi_audio.cpp) at the game's music volume.
#include <stdint.h>
#include <string.h>
#include <vector>
#include "adlmidi.h"
#include "physfsx.h"
#include "hmp.h"
#include "console.h"
#include "SDL.h"

#if defined(HIRAV_FAST) && defined(__riscv_dsp)
// the Andes intrinsics (an enum of theirs is named RELEASE, which the build defines)
#pragma push_macro("RELEASE")
#undef RELEASE
#include <nds_intrinsic.h>
#pragma pop_macro("RELEASE")
#endif

#ifndef HIRAV_MUSIC_EMULATOR
#define HIRAV_MUSIC_EMULATOR ADLMIDI_EMU_DOSBOX
#endif

using namespace dcx;

namespace {

ADL_MIDIPlayer *s_player;
bool s_failed, s_playing, s_paused;
int s_volume = 8;                       // the game's 0..8
std::vector<uint8_t> s_song;            // the MIDI file playing (libADLMIDI keeps a pointer)

// A BNK file from the HOG, whole.
std::vector<uint8_t> read_whole(const char *name)
{
	std::vector<uint8_t> d;
	if (auto fp{PHYSFSX_openReadBuffered(name).first})
	{
		d.resize(PHYSFS_fileLength(fp));
		if (PHYSFSX_readBytes(fp, d.data(), d.size()) != d.size())
			d.clear();
	}
	return d;
}

// AdLib Visual Composer bank: a 28-byte header (entries used at 8, the name
// table's offset at 12, the instruments' at 16), 12-byte name records (the
// instrument's index, a flag byte -- HMI's drum key -- and a name), 30-byte
// instruments (mode, voice, the modulator's 13 bytes, the carrier's 13, the
// two waveforms). Each operator: KSL, MULT, FB, AR, SL, EG, DR, RR, TL, AM,
// VIB, KSR, CON.
bool load_bank(const char *name, const bool percussive)
{
	const auto d{read_whole(name)};
	if (d.size() < 28)
		return false;
	auto u16 = [&](size_t o) { return unsigned(d[o] | d[o + 1] << 8); };
	auto u32 = [&](size_t o) { return unsigned(d[o] | d[o + 1] << 8 | d[o + 2] << 16 | unsigned(d[o + 3]) << 24); };
	const unsigned used = u16(8), names = u32(12), data = u32(16);
	ADL_BankId id{static_cast<ADL_UInt8>(percussive), 0, 0};
	ADL_Bank bank;
	if (adl_getBank(s_player, &id, ADLMIDI_Bank_Create, &bank) < 0)
		return false;
	for (unsigned n = 0; n < used && n < 128; ++n)
	{
		const size_t rec = names + n * 12;
		if (rec + 12 > d.size())
			return false;
		const unsigned index = u16(rec);
		const size_t at = data + size_t(index) * 30;
		if (at + 30 > d.size())
			return false;
		const uint8_t *const mod = &d[at + 2], *const car = &d[at + 15];
		ADL_Instrument ins{};
		ins.version = ADLMIDI_InstrumentVersion;
		ins.percussion_key_number = percussive ? d[rec + 2] : 0;
		ins.inst_flags = ADLMIDI_Ins_2op;
		ins.fb_conn1_C0 = uint8_t(mod[2] * 2 + mod[12]);
		// operators[0] the carrier, [1] the modulator (libADLMIDI's order)
		const uint8_t *const ops[2] = {car, mod};
		const uint8_t waves[2] = {d[at + 29], d[at + 28]};
		for (unsigned k = 0; k < 2; ++k)
		{
			const uint8_t *const o = ops[k];
			ADL_Operator &r = ins.operators[k];
			r.avekf_20 = uint8_t(o[9] << 7 | o[10] << 6 | o[5] << 5 | o[11] << 4 | o[1]);
			r.atdec_60 = uint8_t(o[3] << 4 | o[6]);
			r.susrel_80 = uint8_t(o[4] << 4 | o[7]);
			r.waveform_E0 = waves[k];
			r.ksl_l_40 = uint8_t(o[0] << 6 | o[8]);
		}
		if (adl_setInstrument(s_player, &bank, n, &ins) < 0)
			return false;
	}
	return true;
}

bool ensure_player()
{
	if (s_player)
		return true;
	if (s_failed)
		return false;
	s_failed = true;
	s_player = adl_init(48000);
	if (!s_player)
		return false;
	// the emulated chip runs at the mix's 48 kHz itself (DOSBox's own way):
	// no resampling from the OPL3's 49716 Hz, and no divide a sample. First:
	// each setting resets the chip, and a chip's first reset at a rate builds
	// that rate's envelope tables (some 130 M instructions), so only 48 kHz's
	adl_setRunAtPcmRate(s_player, 1);
	adl_switchEmulator(s_player, HIRAV_MUSIC_EMULATOR);
	adl_setNumChips(s_player, 1);
	adl_reserveBanks(s_player, 2);
	if (!load_bank("melodic.bnk", false) || !load_bank("drum.bnk", true))
	{
		con_printf(CON_URGENT, "music: no melodic.bnk/drum.bnk -- no music");
		adl_close(s_player);
		s_player = nullptr;
		return false;
	}
	adl_setVolumeRangeModel(s_player, ADLMIDI_VolumeModel_HMI);
	adl_setHTremolo(s_player, 1);
	adl_setHVibrato(s_player, 1);
	s_failed = false;
	return true;
}

}  // namespace

namespace dcx {

// songs.cpp's: a song by its file name (an .hmp, or a .mid), looped if asked;
// false if it cannot be played.
// Each under the audio lock (SDL_LockAudio): the sound is mixed on an audio
// thread too, and it plays from s_player. The song is read and converted
// outside it, so a file being read never holds up the sound.
bool hirav_music_play(const char *filename, const int repeat)
{
	SDL_LockAudio();
	s_playing = false;
	SDL_UnlockAudio();
	auto &&[mid, err]{hmp2mid(filename)};
	if (err != hmp_open_error::None || mid.empty())
	{
		con_printf(CON_URGENT, "music: %s: not read (%u)", filename, static_cast<unsigned>(err));
		return false;
	}
	SDL_LockAudio();
	bool ok = ensure_player();
	if (ok)
	{
		s_song = std::move(mid);
		ok = adl_openData(s_player, s_song.data(), s_song.size()) >= 0;
		if (ok)
		{
			adl_setLoopEnabled(s_player, repeat ? 1 : 0);
			s_playing = true;
			s_paused = false;
		}
	}
	SDL_UnlockAudio();
	if (s_player && !ok)
		con_printf(CON_URGENT, "music: %s: %s", filename, adl_errorInfo(s_player));
	else if (ok)
		con_printf(CON_VERBOSE, "music: %s", filename);
	return ok;
}

void hirav_music_stop()
{
	SDL_LockAudio();
	s_playing = false;
	if (s_player)
		adl_panic(s_player);
	SDL_UnlockAudio();
}

void hirav_music_pause(const bool pause)
{
	SDL_LockAudio();
	s_paused = pause;
	SDL_UnlockAudio();
}

void hirav_music_volume(const int volume)
{
	SDL_LockAudio();
	s_volume = volume < 0 ? 0 : volume > 8 ? 8 : volume;
	SDL_UnlockAudio();
}

}

// A run of 48 kHz stereo frames of the music, added into the mix.
void hirav_music_mix(int32_t *stereo, const unsigned frames)
{
	if (!s_playing || s_paused || !s_volume || !s_player)
		return;
#if defined(HIRAV_FAST)
	// the chip's own sums (16-bit samples, in a 32-bit container: no clip),
	// clipped here as adl_play would (adl_cvtS16), as they are added in
	static constexpr ADLMIDI_AudioFormat raw{ADLMIDI_SampleType_S16, sizeof(int32_t), 2 * sizeof(int32_t)};
	alignas(32) int32_t buf[1024 * 2];
#else
	int16_t buf[1024 * 2];
#endif
	for (unsigned done = 0; done < frames;)
	{
		const unsigned n = frames - done < 1024 ? frames - done : 1024;
#if defined(HIRAV_FAST)
		const int got = adl_playFormat(s_player, int(2 * n), reinterpret_cast<ADL_UInt8 *>(buf),
			reinterpret_cast<ADL_UInt8 *>(buf + 1), &raw);
#else
		const int got = adl_play(s_player, int(2 * n), buf);
#endif
		if (got <= 0)
		{
			s_playing = false;		// the song is over (not looped)
			return;
		}
		int32_t *const o = stereo + 2 * done;
#if defined(HIRAV_FAST)
		const int vol = s_volume;
		for (int i = 0; i < got; ++i)
		{
#if defined(__riscv_dsp)
			const int32_t x = __nds__sclip32(buf[i], 15);
#else
			const int32_t x = buf[i] < -32768 ? -32768 : buf[i] > 32767 ? 32767 : buf[i];
#endif
			o[i] += vol == 8 ? x : x * vol / 8;
		}
#else
		for (int i = 0; i < got; ++i)
			o[i] += buf[i] * s_volume / 8;
#endif
		done += unsigned(got) / 2;
	}
}
