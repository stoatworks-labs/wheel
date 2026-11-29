#include "Clock.h"

#include <algorithm>

namespace wheel
{
namespace
{
/// Frames that must agree before the host's clock unit is settled. Several
/// rather than one, so a single odd frame at load cannot decide it alone.
constexpr int kClockVotes = 4;
} // namespace

void Clock::Update( double hostTime )
{
	jumped   = false;
	repeated = false;

	//The wall clock is in seconds, so the unit question does not arise for it
	//and the scale is never applied to it. It is what a frame runs on when
	//there is no host clock at all -- the offline harness before it starts
	//driving SetTime, or a host that never calls it -- and while the host's
	//unit is still being voted on.
	const double wallNow = wallSeconds();
	const bool hostTicks = hostTime >= 0.0;

	//-------------------------------------------------------------------------
	// The same instant, drawn again? Compared on the clock that is driving:
	// the host's number when there is one (before its unit is settled, any
	// change at all is a new instant, because the wall clock moves between two
	// draws of the same one), the wall clock when there is not.
	//-------------------------------------------------------------------------
	bool candidate = false;
	if( counted )
	{
		if( hostTicks && lastRawTime >= 0.0 )
		{
			const double rawStep = hostTime - lastRawTime;
			candidate            = clockScale != 0.0 ? rawStep >= 0.0 && rawStep * clockScale < kRepeatSeconds
			                                         : rawStep == 0.0;
		}
		else if( !hostTicks && lastRawTime < 0.0 )
		{
			const double step = wallNow - lastWallTime;
			candidate         = step >= 0.0 && step < kRepeatSeconds;
		}
	}
	if( candidate )
	{
		//A repeat leaves everything where the instant's first draw put it:
		//frameSeconds, now, and the readings the next frame and the next vote
		//are measured from.
		if( ++repeatRun <= kMaxRepeats )
		{
			repeated = true;
			return;
		}
		//Past kMaxRepeats the clock has stopped, and every draw counts again.
	}
	else
	{
		repeatRun = 0;
	}

	//-------------------------------------------------------------------------
	// Decide the unit by measuring the host's clock against a real one. The
	// ratio is ~1 for a seconds host and ~1000 for a milliseconds host, and
	// nothing plausible sits between, so both bands are wide and a frame
	// fitting neither simply does not vote. Deciding it from the magnitude of
	// a single delta instead -- the obvious way -- distinguishes nothing
	// between 0.5 and 2.0 and can lock to "seconds" off a burst of
	// sub-millisecond frames at load, which is exactly the millisecond host's
	// wrong answer. Both readings are from counted frames, so the wall
	// interval is a whole frame and not the gap since the last repeat draw.
	//-------------------------------------------------------------------------
	if( clockScale == 0.0 && hostTicks && lastRawTime >= 0.0 && lastWallTime >= 0.0 )
	{
		const double hostDelta = hostTime - lastRawTime;
		const double wallDelta = wallNow - lastWallTime;

		//A paused host, a looping clip or a stalled frame tells us nothing.
		if( hostDelta > 0.0 && wallDelta >= 0.0005 )
		{
			const double ratio = hostDelta / wallDelta;
			if( ratio > 0.1 && ratio < 10.0 )
				++secondsVotes;
			else if( ratio > 100.0 && ratio < 10000.0 )
				++millisVotes;

			if( secondsVotes >= kClockVotes || millisVotes >= kClockVotes )
				clockScale = millisVotes > secondsVotes ? 0.001 : 1.0;
		}
	}

	//-------------------------------------------------------------------------
	// The frame. Every step is taken on ONE clock: the host's own step once
	// its unit is known -- including the frame it was decided on, which a
	// step from the last wall reading to this host reading would turn into
	// the distance between two origins -- and the wall's until then.
	//-------------------------------------------------------------------------
	if( counted )
	{
		double delta = 0.0;
		if( hostTicks && clockScale != 0.0 && lastRawTime >= 0.0 )
			delta = ( hostTime - lastRawTime ) * clockScale;
		else
			delta = wallNow - lastWallTime;

		//Backwards counts as a jump too. A host that loops a clip or scrubs the
		//transport hands over a negative delta, and an envelope asked to
		//integrate one runs backwards through its own history.
		jumped       = delta < 0.0 || delta > kMaxFrameSeconds;
		frameSeconds = std::clamp( delta, kMinFrameSeconds, kMaxFrameSeconds );
		now += frameSeconds;
	}
	else
	{
		frameSeconds = 1.0 / 60.0;
		now          = 0.0;
	}

	counted = true;
	if( hostTicks )
		lastRawTime = hostTime;
	lastWallTime = wallNow;
}

void Clock::Reset()
{
	startTime    = std::chrono::steady_clock::now();
	lastRawTime  = -1.0;
	lastWallTime = -1.0;
	now          = 0.0;
	counted      = false;
	jumped       = false;
	repeated     = false;
	repeatRun    = 0;
	//clockScale deliberately survives: the host has not changed, and re-deciding
	//costs several frames of wrong-rate envelopes every time Reset is hit.
}

} // namespace wheel
