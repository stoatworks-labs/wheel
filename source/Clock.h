#pragma once

#include <chrono>

/**
	How long the last frame was, which FFGL does not say.

	Three problems, all of which look trivial and are not.

	**What unit is the host's clock in?** The FFGL header never says. Resolume
	hands over milliseconds -- measured live in Arena 7.27.1 at 20.0 per frame at
	its 50 fps, and the SDK's own Particles sample divides by 1000 -- while the
	offline harness, and any host taking the header's silence at face value,
	sends seconds. Guess wrong here and everything timed in seconds runs 1000x
	fast or 1000x slow -- a Saccade Time of 0.1 s becomes 100 s, and the onset
	detector's refractory period and floor stop following the music. So the
	unit is *measured* against a wall clock over the first few frames and then
	stuck to. Until it is settled the frame runs on the wall clock, and the
	frame where it switches to the host's takes the HOST's own step: a step
	measured across the two clocks is the distance between two origins
	(Arena's clock is ~1e5 s, the wall's a fraction of one), which clamps to a
	1/24 s frame and counts as a jump that resets the onset detector.
	`whtest --hostclock` is the check that sends milliseconds without
	declaring them; the rest of the harness declares its unit.

	**Is this a new frame at all?** Resolume draws one instant two or more
	times -- preview, output, thumbnails -- with SetTime repeating the same
	time. A draw whose host time moved by less than kRepeatSeconds is that
	instant again (`Repeated()`): nothing advances, and the caller draws what it
	drew the first time. More than kMaxRepeats in a row is a stopped clock,
	and every draw counts again. The unit's votes are taken between counted
	frames only, so the repeats cannot shorten the wall interval a vote is
	measured over.

	**How long was this frame?** The difference between two readings, clamped.
	Unclamped, the first frame after a window drag or a transport scrub reports
	half a second, every envelope jumps to its target at once, and the picture
	takes a visible lurch for one frame. Clamping is one line and it is not
	optional.

	This is vectrix's Clock with the sample-rate arithmetic removed -- that
	plugin needs to know how many audio samples a frame is worth and this one
	only needs the seconds. Kept as a copy rather than shared: the fleet has no
	common library, and a header shared between two repos by hand is a header
	that diverges silently.
*/
namespace wheel
{
class Clock
{
public:
	/// Advance to this frame. `hostTime` is whatever the host last handed to
	/// SetTime, or negative if it never called it.
	void Update( double hostTime );

	/// Declare the host's unit instead of letting Update infer it. The offline
	/// harness renders as fast as the GPU allows, so the calibration -- which
	/// measures host time against real elapsed time -- has nothing to measure.
	void SetScaleForTest( double scale )
	{
		clockScale = scale;
	}

	/// Seconds since the plugin started. Monotonic.
	double Now() const
	{
		return now;
	}

	/// The frame just entered, in seconds, already clamped. On a repeat it is
	/// the instant's own frame, unchanged.
	float FrameSeconds() const
	{
		return static_cast< float >( frameSeconds );
	}

	/// True on a frame whose raw delta was outside every plausible bound -- a
	/// scrub, a stall, or the transport jumping. The audio analysis resets on
	/// one rather than trying to follow it.
	bool Jumped() const
	{
		return jumped;
	}

	/// True on a second (third...) draw of the same instant: the caller must
	/// not advance anything, and should draw what it drew the first time.
	bool Repeated() const
	{
		return repeated;
	}

	/// 1.0 for a seconds host, 0.001 for a milliseconds host, 0.0 undecided.
	double ClockScale() const
	{
		return clockScale;
	}

	void Reset();

	/// A draw whose host time moved by less than this is the same instant
	/// drawn again. Half a millisecond is 2000 fps.
	static constexpr double kRepeatSeconds = 0.0005;

	/// More repeats in a row than any host draws one instant for. Past this
	/// the clock is stuck, and every draw counts as a frame again.
	static constexpr int kMaxRepeats = 8;

private:
	/// Shorter than this is a duplicated call or a clock that has not moved;
	/// longer is a stall or a scrub. Both are clamped rather than believed.
	static constexpr double kMinFrameSeconds = 1.0 / 240.0;
	static constexpr double kMaxFrameSeconds = 1.0 / 24.0;

	double wallSeconds() const
	{
		return std::chrono::duration< double >( std::chrono::steady_clock::now() - startTime ).count();
	}

	std::chrono::steady_clock::time_point startTime = std::chrono::steady_clock::now();

	double clockScale   = 0.0;
	int secondsVotes    = 0;
	int millisVotes     = 0;
	double lastRawTime  = -1.0;///< host time at the last COUNTED frame, -1 for none
	double lastWallTime = -1.0;///< wall time at the last counted frame, -1 for none
	double now          = 0.0;
	double frameSeconds = 1.0 / 60.0;
	bool counted        = false;///< a frame has been counted since Reset
	bool jumped         = false;
	bool repeated       = false;
	int repeatRun       = 0;
};

} // namespace wheel
