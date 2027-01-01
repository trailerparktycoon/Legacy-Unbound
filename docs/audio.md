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

The game's DirectSound functions are thin wrappers, each around one method that names
it. Several labels in `symbols.txt` are on the wrong wrapper:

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

The rest are as named. The game never calls GetCaps, GetSpeakerConfig or the 3D
SetAllParameters, but the port provides them, and the usual buffer calls.

### How the game uses them

- `_aud_init` creates one device and 14 buffers. Each is 12 kHz mono 16-bit PCM, with
  no data yet, going to the front left and right.
- For each sound, the driver calls SetFormat, SetFrequency, SetBufferData (its own
  memory) and Play, with flags 2 (once) or 3 (looping). The format is 12 kHz PCM or
  mono Xbox ADPCM.
- It polls GetStatus. For the 14th buffer, which streams, it polls
  GetCurrentPosition.
- `XAudioCalculatePitch` gives 4096ths of an octave from 48 kHz.

## Xbox ADPCM

Format tag 0x0069. Each block holds 64 samples per channel in 36 bytes:

    int16 first sample, uint8 step index (0..88), uint8 zero,
    32 bytes of 4-bit IMA codes, low nibble first

The decoder uses the public IMA ADPCM tables. A block is the header's sample and 63
decoded codes. The 64th code is padding, which I checked against the disc's music.

Stereo buffers use the IMA ADPCM WAV layout. The game plays stereo music as two mono
voices.

## Mixer

- **Rate:** each voice is resampled to 48 kHz. SetPitch and SetFrequency overwrite
  each other.
- **Volume:** hundredths of a dB, added together. -10000 is silence. Bin 0 is left,
  bin 1 right, and bin 2 both at -3 dB. Other bins are ignored.
- **Headroom:** each voice is 6 dB down, as the Xbox does by default. Without it the
  mix clips. Mix-bin headroom isn't modelled.
- **Looping** wraps into the loop region. A sound that reaches its end stops and
  rewinds.
- **Play** resumes where Stop left off, unless bit 1 (`DSBPLAY_FROMSTART`) is set.
- **3D calls** are accepted and ignored.
- **Precision:** the sum keeps 4 extra bits and is rounded once.

### Resampling

Almost everything the game plays is at 12 or 24 kHz. Linear interpolation dulls the
treble and adds a metallic fizz. So the mixer uses a 16-tap windowed sinc filter in
512 phases, built at start.

- The false tones it leaves are about 80 dB down (`test_resample_images` checks for
  more than 60).
- A voice at 48 kHz with no pitch is copied unchanged.
- A loop's end runs into its start with no click.
- `GDL_AUDIO_RESAMPLE=linear` brings the old way back.

Only what you hear changes. Positions and status, which the game reads, don't.

### Clicks: volume ramps and release tails

The game stops, restarts and moves voices in the middle of a sound, which cuts the
waveform and clicks. The original does the same. The mixer smooths it:

| What | How | Setting in the code |
| --- | --- | --- |
| A volume change | takes up to 5 ms | `GDL_MIX_RAMP` |
| A sound starting | fades in over 1 ms | `GDL_MIX_FADE` |
| A sound cut off or ending | its last value falls to silence in about 10 ms | `GDL_MIX_TAIL` |

Positions and status are unchanged.

### Limiter

Four players in a big fight still go past full scale, which sounds harsh. The output
goes through a peak limiter with a ceiling of 30000 (about -0.8 dB). It acts at once,
without delay, and recovers over 60 ms. Below the ceiling the mix is unchanged.

`GDL_AUDIO_LIMIT=0` turns it off.

### Recording the mix

`GDL_AUDIO_DUMP=<file.wav>` writes everything the game mixes, on the fixed clock,
whether or not a device plays it. The same run and pad script give the same file.

A recording comes from the player's disc, so keep it out of the repo.

### Cursors and status

- **Play cursor:** the byte offset of the next source frame. For ADPCM, the start of
  its block.
- **Write cursor:** one frame or block past it.
- **GetStatus:** `DSBSTATUS_PLAYING` and `DSBSTATUS_LOOPING`.
- **GetTime:** the audio mixed so far, in 100 ns units.

### Clock and determinism

- **Fixed clock:** `gdl_audio_frame` mixes exactly 800 frames (1/60 s) each game
  frame into a ring, and SDL's callback plays from it. If nothing plays it, the oldest
  frames are dropped. The result depends only on the game's calls.
- **Real clock:** SDL's callback mixes what it needs.

The same calls give the same output, byte for byte (tested).

### Netplay: the cushion

In a session, a frame may wait for another player's pads. With only a frame of sound
ready, any wait is heard as a sputter. So a session keeps a 70 ms cushion:

- Playback starts once the ring holds 70 ms, and runs up to 0.5% faster or slower to
  keep it there.
- If it still runs dry, it waits for the whole cushion again. That is one clean gap
  instead of crackling.
- It adds 70 ms of delay to the sound, in sessions only.

`GDL_AUDIO_CUSHION_MS` changes it. 0 turns it off, and a number also turns it on
outside sessions. The log says `gdl: audio: the sound ran dry N times so far`.

On a test connection with jitter, the sound ran dry about 160 times a minute without
the cushion, and once with it.

### Threads

One spinlock (`SDL_AtomicLock`) guards the voices. The game's thread takes it in each
call, and SDL's thread while mixing.

Sample data is read in place from the game's memory, so the game must not free it
while the buffer can play.

## Not done yet

- `IDirectSoundStream`, which the Xbox's movie player uses, is a stub. The port's own
  movie player uses a looping buffer instead ([movies.md](movies.md)).
- 3D sound, effects, notifications and mix-bin headroom.
- The layouts of `DSCAPS`, `DS3DBUFFER` and `DS3DLISTENER`, and the value of
  `DSSPEAKER_STEREO`, are unchecked. The game doesn't use them.
