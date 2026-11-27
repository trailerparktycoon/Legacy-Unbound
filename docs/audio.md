# Audio: Xbox DirectSound on SDL2

`src/platform/xdk/audio/` replaces the Xbox DirectSound library with a
software mixer on the SDL audio device (48 kHz, S16 stereo, opened by
`src/platform/sdl/platform.c`). The header is `include/xdk/dsound.h`.

| File | What it does |
| --- | --- |
| `dsound.c` | the device object, buffers and their controls |
| `mix.c` | the mixer, the fixed-clock ring, `gdl_audio_mix` and `gdl_audio_frame` |
| `adpcm.c` | Xbox ADPCM block decoder |
| `tests/test_dsound.c` | headless tests (`xdk_audio_dsound`) |

## What the game calls

`docs/platform-api.md` counts 11 named DSound functions plus 14 calls into
DSOUND code that `symbols.txt` doesn't name. Disassembling each callee in
the player's XBE (observation only, with capstone as
`tools/scripts/platform_api.py` does) shows the flat functions are thin
wrappers: they turn the interface pointer into the object (the device
interface sits 8 bytes in, the buffer interface 0x1C bytes in) and call one
`CDirectSound`/`CDirectSoundBuffer` method, which names them. Several
`symbols.txt` labels in this range are on the wrong wrapper:

| Address | `symbols.txt` says | Wraps | So it is | Calls from |
| --- | --- | --- | --- | --- |
| 0xD5A0E | `_IDirectSound_GetCaps@8` | `CDirectSound::GetTime` | `IDirectSound_GetTime@8` | wmvplayer 2 |
| 0xD5A2A | `_IDirectSound_GetSpeakerConfig@8` | `CDirectSoundBuffer::SetVolume` | `IDirectSoundBuffer_SetVolume@8` | iop 1 |
| 0xD5A46 | (unnamed) | 0xD59C0 (the map's `CDirectSoundBuffer::SetPitch`, same size) | `IDirectSoundBuffer_SetMixBinVolumes@8`: `SetChannelVolume` passes a DSMIXBINS from its stack | iop 1 |
| 0xD5A62 | (unnamed; `SetLoopRegion@12` is labelled at 0xD5A7E, inside it) | `CDirectSoundBuffer::Play` | `IDirectSoundBuffer_Play@16` | iop 2 |
| 0xD5A86 | (unnamed) | 0xD5579, which calls `CMcpxBuffer::Stop` | `IDirectSoundBuffer_Stop@4` | iop 3 |
| 0xD5A9E | `_IDirectSoundBuffer_GetStatus@8` | 0xD55C8 | (as named) | iop 4 |
| 0xD5ABA | `_IDirectSoundBuffer_GetCurrentPosition@12` | 0xD5619 | (as named) | iop 2 |
| 0xD5ADA | (unnamed) | tail jump to `CDirectSoundStream::Pause` | `IDirectSoundStream_Pause@8` | wmvplayer 3 |
| 0xD5ADF | (unnamed) | `CDirectSound::DoWork` on the global device | `DirectSoundDoWork@0` | wmvplayer 1 |
| 0xD5DE7 | (unnamed) | `CDirectSoundBuffer::SetFormat` | `IDirectSoundBuffer_SetFormat@8` | iop 2 |
| 0xD5E03 | (unnamed) | `CDirectSoundBuffer::SetFrequency` | `IDirectSoundBuffer_SetFrequency@8` | iop 2 |
| 0xD6295 | `_IDirectSound_SetAllParameters@12` | `CDirectSoundBuffer::SetBufferData` | `IDirectSoundBuffer_SetBufferData@12` | iop 2 |

The rest (`DirectSoundCreate@12`, `DirectSoundCreateBuffer@8`,
`IDirectSound_CreateSoundBuffer@16`, `IDirectSound_AddRef@4`,
`IDirectSound_Release@4`, `IDirectSoundBuffer_AddRef@4`) are as named.
The 10 unnamed IOP calls are SetPitch 1, Play 2, Stop 3, SetFormat 2 and
SetFrequency 2; the 4 WMV calls are stream Pause 3 and DoWork 1.

So the game never calls GetCaps, GetSpeakerConfig or the 3D
SetAllParameters. The port still provides them, with the usual buffer set
(Lock, Unlock, SetCurrentPosition, SetLoopRegion, SetHeadroom, SetMixBins,
SetMixBinVolumes, SetPosition, SetVelocity, SetAllParameters).

### How the game uses them

- `_aud_init` creates one device and 14 buffers. Each `DSBUFFERDESC` is
  `{0x18, 0xA0, 0, &wfx, &mixbins, 0}`: control frequency and volume, no
  bytes (the data comes later), 12 kHz mono 16-bit PCM, and two mix bins,
  front left and right at 0 dB. It AddRefs each buffer.
- The IOP sound driver (`adsAssignVoices`, `samplePlayOnVoice`,
  `voicePlayNextSample`) then per voice calls SetFormat, SetFrequency,
  SetBufferData (pointing at its own sample memory) and Play with flags 2
  (once) or 3 (looping). The formats are 12 kHz mono 16-bit PCM, or
  `{0x69, 1 channel, 48000 Hz, 27000 B/s, block 36, 4 bits, cbSize 2,
  64 samples per block}`. It polls GetStatus and, for the stream buffer
  (the 14th), GetCurrentPosition.
- `XAudioCalculatePitch` computes `round(4096 * log2(freq / 48000))`, so a
  pitch is 4096ths of an octave from 48 kHz. SetPitch uses that.

## Xbox ADPCM

Format tag 0x0069. Each block holds 64 samples per channel in 36 bytes:

    int16 first sample, uint8 step index (0..88), uint8 zero,
    32 bytes of 4-bit IMA codes, low nibble first

The decoder uses the public IMA ADPCM step and index tables. Checked on
the disc (the stereo `STREAMS/*.ads` music, 24 kHz, blocks interleaved per
channel every 36 bytes; observation only, nothing kept):

- every header has its fourth byte 0 and a step index at most 88;
- the last nibble of every block is 0, and the next block's step index
  equals the index after 63 codes in every block checked (thousands, two
  streams). So a block is the header sample plus 63 decoded codes, and the
  64th code is padding.

Stereo buffers use the IMA ADPCM WAV layout (both headers, then 4 bytes of
codes per channel in turn). The game itself only plays mono ADPCM buffers;
the driver plays the stereo streams as two mono voices.

## Mixer

- Each voice is resampled with linear interpolation in Q16 fixed point,
  at `frequency / 48000` (SetFrequency 0 means the format's rate; SetPitch
  and SetFrequency overwrite each other).
- Volume and mix-bin volumes are hundredths of a dB, added together and
  turned into a Q16 gain `10^(dB/20)`; -10000 is silence. Bin 0 goes left,
  bin 1 right, bin 2 (centre) to both at -3 dB; other bins are ignored. A
  buffer created without mix bins plays to front left and right.
- Voice headroom comes off every bin, as on the Xbox: the XDK's
  `CDirectSoundVoiceSettings::Initialize` (0xD5F99 in the retail XBE) gives
  a buffer 600 (6 dB) unless it is 3D, mix-in or effects-in, and its
  SetVolume and `ConvertVolumeValues` subtract it from the volume. The game
  never calls SetHeadroom, so every voice it plays is 6 dB down. Without
  it the combat mix clipped: a headless real-clock A1 had 2.4% of its
  samples at full scale, F2 5.8%. Mix-bin headroom (`SetMixBinHeadroom`,
  one 6 dB step per speaker bin by default) is not modelled.
- Looping wraps into the loop region (SetLoopRegion, bytes; length 0 means
  to the end). A one-shot that reaches the end stops and rewinds to 0.
- Play with bit 1 (`DSBPLAY_FROMSTART`, the game's flag 2) restarts from
  the start; without it Play resumes where Stop left off.
- 3D calls are accepted and ignored.

### Cursors and status

GetCurrentPosition's play cursor is the byte offset of the next source
frame the mixer reads (for ADPCM, the start of its block). The write cursor
is one block past it (one PCM frame, or one ADPCM block), wrapped. Both are
wrapped into the buffer as soon as the mixer passes the end, so they always
match what has been mixed. GetStatus reports `DSBSTATUS_PLAYING` and
`DSBSTATUS_LOOPING`. GetTime is the mixed audio in 100 ns units.

### Clock and determinism

- Fixed clock (`gdl_config.fixed_clock`, on when headless):
  `gdl_audio_frame`, called once per frame before the clock advances, mixes
  exactly 800 frames (48000 / 60) into a 16384-frame ring. The SDL callback
  only drains it (in netplay through a cushion, below); an underrun plays
  silence, and when nothing drains (a
  headless run going faster than real time) the oldest frames are dropped.
  Cursors and output depend only on the frame count and the game's calls.
- Real clock: the SDL callback mixes what it asks for.

### Netplay: the cushion

In a netplay session (docs/netplay.md) every frame mixes 1,632 frames (34
ms) and then may wait for another console's pads. With only about a frame
in the ring, any wait of more than a few milliseconds left the device with
nothing to play: silence for a moment, on every console at once, heard as
a sputter whenever the network jittered.

In a session the callback therefore keeps a cushion: it starts playing
only once the ring holds 70 ms, plays the ring a hair faster or slower
than 48 kHz to keep it there (linear interpolation, at most 0.5% either
way, which nobody hears), and if it still runs dry, waits for the whole
cushion again, which is one clean gap instead of crackle. It costs 70 ms of
sound latency, in sessions only. What is mixed is unchanged; only when the
device plays it moves. `GDL_AUDIO_CUSHION_MS` sets the cushion (0 turns it
off; a number also turns it on outside sessions). Sessions log
`gdl: audio: the sound ran dry N times so far` at most every 2 s when the
count changes.

| Date | Run | Result |
| --- | --- | --- |
| 2026-11-26 | pc64 host and joiner, paced, through badnet.py (40 ms round trip, ±25 ms jitter), delay forced to 2 so frames keep waiting, 1,800 frames | Without the cushion (`GDL_AUDIO_CUSHION_MS=0`) the sound ran dry 156 times on the host and 164 on the joiner in the minute; with it, once on each, while the game was still loading. MATCH both. |

The mixer is integer-only after the gain and rate conversions, so two runs
of the same calls give byte-identical output (tested).

### Threads

One spinlock (`SDL_AtomicLock`) guards the voice list and every field the
mixer reads; the game thread takes it in each call, the SDL thread while
mixing or draining. Sample data set with SetBufferData is read in place
from the game's memory, as on the Xbox, so the game must not free it while
the buffer can play.

## Not done yet

- `IDirectSoundStream` (the Xbox WMV player's movie audio) is a stub:
  Pause returns S_OK and nothing streams. `CreateSoundStream` isn't called
  directly. The 64-bit builds' own movie player plays its sound through a
  looping `DirectSoundCreateBuffer` buffer instead ([movies.md](movies.md)).
- No 3D, effects, notifications, or mix-bin headroom.
- `DSCAPS`, `DS3DBUFFER` and `DS3DLISTENER` aren't filled by the game, so
  their layouts (four counters; the public DirectSound 3D layouts, 64 bytes
  each) are unchecked against it. `DSSPEAKER_STEREO`'s value is unchecked
  too.
