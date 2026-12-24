//! What the server makes of a movement update from the client that simulates an aircraft (or a canopy, or cargo)
enum R3D_EMoveCheck
{
	ACCEPT,
	SKIP,	//!< late or too many: dropped, nothing wrong with the owner
	REFUSE	//!< not possible for something that was where the last accepted update put it
}

//! Server check of the movement updates a client owner sends (R3D_NwkPlaneMovementComponent). It asks only whether the
//! aircraft could have got there: numbers that are numbers, a speed it can have, and a place it can reach from the last
//! accepted one in the time between them. It never looks at how the aircraft is flown, so turbulence, hard turns and
//! impacts pass, and it adds no delay: an accepted update goes on at once and unchanged.
//! The time between two updates is the sender's (updates bunch up and arrive late, so the arrival times say little), and
//! the sender's clock is held to the server's: it may not gain on it by more than CLOCK_SLACK.
//! Uses no engine state, so tests can feed it recorded flights.
class R3D_OwnerMoveCheck
{
	static const float CLOCK_SLACK = 3000;		// ms the sender's clock may be ahead of what the first update showed
	static const float CLOCK_DRIFT = 0.02;		// how fast that reference follows a sender's clock that runs fast
	static const float DRIFT_STEP = 64;			// ms of that taken at once: a float of some hours in ms holds no fractions
	static const float SETTLE_TIME = 5000;		// ms after an owner's first update in which the reference is still being found:
	static const int SETTLE_UPDATES = 20;		// ... or this many updates, if they take longer
	static const float SETTLE_SLACK = 8000;		// ... the first may have been held up, by up to this many ms
	static const float SPEED_MARGIN = 1.2;
	static const float ACCELERATION = 60;		// m/s2 it may have gained and lost again between two updates
	static const float ACCELERATION_TIME = 2;	// s it can keep that up
	static const float SPEED_STEP = 40;			// m/s of speed gained beyond ACCELERATION in all ...
	static const float SPEED_DRAIN = 10;		// ... of which this much is forgotten a second
	static const float BACKLOG = 1;				// s the sender's time between two updates may exceed the server's ...
	static const float BACKLOG_ACCELERATION = 15;	// ... at full allowance; the rest counts as flight as it was, with this much
	static const float SLACK = 60;				// m of unexplained movement in all ...
	static const float SLACK_DRAIN = 20;		// ... of which this much is forgotten a second
	static const float OWNED_SLACK = 0.5;		// s a new owner's updates may cover beyond the time it has had it
	static const float HANDOVER_SLACK = 150;	// m for the first update of a new owner, whose copy was a little elsewhere
	static const float HANDOVER_TIME = 2;		// s the same
	static const float MAX_TURN = 60;			// rad/s
	static const float UPDATE_RATE = 40;		// updates a second passed on (an owner sends 15-20) ...
	static const float UPDATE_BURST = 120;		// ... and this many at once after a hold-up on the way
	static const float JUMP_RADIUS = 150;		// m around the place given to AllowJump
	static const float PUT_BACK_RADIUS = 20;	// m the same around the place it is put back to
	static const float JUMP_TIME = 10000;		// ms it stays allowed
	static const float JUMP_CARRY = 3;			// s it may have moved on from there, at the speed the server knows it had
	static const int JUMP_USES = 3;				// jumps on their way at once: each one asked for is good for one
	static const float RESYNC_TIME = 1000;		// ms a sender's clock must be steady at a new time before that is taken
	static const float RESYNC_EVERY = 30000;	// ms between two of those: each gives CLOCK_SLACK anew
	static const float RESYNC_SPREAD = 700;		// ms of travel time those updates may differ by
	static const float COAST_AFTER = 15000;		// ms after the server let go of it (a launch, a drop) with no such check
	static const float COAST_SLACK = 500;		// J/kg an engineless thing may gain from gusts and knocks (50 m, or 30 m/s) ...
	static const float COAST_WIND = 40;			// ... and this for each m/s it moves (turning in a wind of 20 m/s)
	static const float COAST_POWER = 50;		// ... and this a second (rising air of 5 m/s)

	float m_fMaxSpeed = 500;	// m/s
	float m_fSettledSpeed;		// m/s from COAST_AFTER on, 0: as before (a canopy that left a fast aircraft)
	bool m_bPowered = true;		// something drives it. Without: height and speed together may only become less
	string m_sWhy;				// why the last update was refused

	protected vector m_vPos;			// last accepted
	protected vector m_vVel;
	protected float m_fStamp;			// ms, sender's time
	protected float m_fAt;				// ms, server's time
	protected float m_fClockBase;		// ms, server's time minus sender's
	protected float m_fDrift;			// ms the reference is still to follow
	protected float m_fFirstBase;		// ms, what the owner's first update showed
	protected float m_fSettledAt;		// ms, server's time from which the reference is taken as found
	protected int m_iSettle;			// updates still to come before it is
	protected bool m_bNewOwner = true;	// nothing accepted from this owner yet
	protected float m_fUsed;			// m of SLACK in use
	protected float m_fTokens = UPDATE_BURST;
	protected float m_fTokensAt;
	protected vector m_vJump;
	protected float m_fJumpAt;
	protected float m_fJumpUntil = -1;
	protected float m_fJumpRadius;
	protected int m_iJumps;				// jumps still allowed
	protected float m_fJumpCarry;		// m/s, as the server knew it when the jump was allowed
	protected float m_fRestartAt;		// ms, server's time it last had it
	protected float m_fOwnerSince;		// ms, server's time the last owner's last update got here (or the server let go)
	protected float m_fOwnTime;			// ms, sender's time counted for this owner since then
	protected float m_fEnergy = -1;		// J/kg an unpowered one had, -1: not looked at yet
	protected float m_fOverSpeed;		// m/s of SPEED_STEP in use
	protected float m_fOddSince = -1;	// ms, server's time of the first of a row of updates from too far ahead
	protected float m_fResyncAt = -RESYNC_EVERY;
	protected float m_fOddBase;			// ms, server's time minus that clock

	//! The server knows where it is (it simulates it, or carries it): the next owner starts from here
	void Restart(vector pos, vector velocity, float now)
	{
		m_vPos = pos;
		m_vVel = velocity;
		m_fAt = now;
		m_fUsed = 0;
		m_fOverSpeed = 0;
		m_fRestartAt = now;
		NewOwner();
	}

	//! Another client simulates it now: its clock is a different one
	void NewOwner()
	{
		m_bNewOwner = true;
		m_fOwnerSince = m_fAt;
		m_fOwnTime = 0;
		m_fJumpUntil = -1;	// what the last owner was told is not for this one
		m_iJumps = 0;
		m_fEnergy = -1;
		m_fOddSince = -1;
	}

	//! The owner may have had it for longer than the server's last look at it says
	void SetOwnedSince(float at)
	{
		m_fOwnerSince = Math.Min(m_fOwnerSince, at);
	}

	//! The server has told the owner to move it there (game master): one jump to it is allowed within JUMP_TIME
	void AllowJump(vector pos, float now, float radius = JUMP_RADIUS)
	{
		m_fJumpRadius = radius;
		m_vJump = pos;
		m_fJumpAt = now;
		m_fJumpCarry = Math.Min(m_vVel.Length(), m_fMaxSpeed);
		if (now > m_fJumpUntil)
			m_iJumps = 0;
		m_iJumps = Math.Min(m_iJumps + 1, JUMP_USES);
		m_fJumpUntil = now + JUMP_TIME;
	}

	//! The server has told the owner to go back to where it was: its updates may still run on from where they are, and go
	//! back there when that has arrived. A place given by the game master stays the one it may go to.
	void AllowPutBack(vector pos, float now)
	{
		if (now > m_fJumpUntil || m_iJumps <= 0 || m_fJumpRadius <= PUT_BACK_RADIUS)
			AllowJump(pos, now, PUT_BACK_RADIUS);
	}

	//! A jump the server asked for is still on its way: its place is where the owner is to be, not the last accepted one
	bool IsJumpPending(float now, out vector place)
	{
		place = m_vJump;
		return now <= m_fJumpUntil && m_iJumps > 0 && m_fJumpRadius > PUT_BACK_RADIUS;
	}

	//! J/kg: height and speed together
	protected static float Energy(vector pos, vector velocity)
	{
		return 9.81 * pos[1] + 0.5 * velocity.LengthSq();
	}

	//! An update of the same owner whose clock is too far ahead. One such is odd and dropped. When they keep coming, steady
	//! among themselves, the clocks have moved apart: true, take the new one.
	protected bool IsNewClock(float sample, float now)
	{
		if (m_fOddSince < 0 || Math.AbsFloat(sample - m_fOddBase) > RESYNC_SPREAD)
		{
			m_fOddSince = now;
			m_fOddBase = sample;
			return false;
		}
		return now - m_fOddSince >= RESYNC_TIME && now - m_fResyncAt >= RESYNC_EVERY;
	}

	protected bool IsSettling(float now)
	{
		return now < m_fSettledAt || m_iSettle > 0;
	}

	//! False for a component that is not a number, or infinite, or beyond any use
	static bool IsUsable(vector v)
	{
		for (int i = 0; i < 3; i++)
		{
			if (!IsUsableNumber(v[i]))
				return false;
		}
		return true;
	}

	static bool IsUsableNumber(float f)
	{
		return f > -1000000 && f < 1000000;	// a comparison with NaN is false
	}

	protected R3D_EMoveCheck Refuse(string why)
	{
		m_sWhy = why;
		return R3D_EMoveCheck.REFUSE;
	}

	R3D_EMoveCheck Check(vector pos, vector turn, float turnW, vector velocity, vector angularVelocity, float stamp, float now)
	{
		m_fTokens = Math.Min(m_fTokens + (now - m_fTokensAt) * 0.001 * UPDATE_RATE, UPDATE_BURST);
		m_fTokensAt = now;
		if (m_fTokens < 1)
			return R3D_EMoveCheck.SKIP;
		m_fTokens -= 1;

		if (!IsUsable(pos) || !IsUsable(turn) || !IsUsableNumber(turnW) || !IsUsable(velocity) || !IsUsable(angularVelocity) || !(stamp >= 0 && stamp < float.MAX))
			return Refuse("not a number");
		float norm = turn.LengthSq() + turnW * turnW;
		if (norm < 0.9 || norm > 1.1)
			return Refuse("not a rotation");
		float speed = velocity.Length();
		float top = m_fMaxSpeed;
		if (m_fSettledSpeed > 0 && now - m_fRestartAt > COAST_AFTER)
			top = Math.Min(top, m_fSettledSpeed);
		if (speed > top)
			return Refuse(string.Format("speed %1 m/s", Math.Round(speed)));
		// a wreck can tumble like this for a moment: not shown to anyone, and no reason to put it back
		if (angularVelocity.Length() > MAX_TURN)
			return R3D_EMoveCheck.SKIP;

		float since = Math.Max((now - m_fAt) * 0.001, 0);
		float sample = now - stamp;
		float time;			// s between the last accepted update and this one
		float limit = SLACK;
		bool newClock = m_bNewOwner;
		bool resync;
		float known = m_vVel.Length();
		if (m_bNewOwner)
		{
			// what it says of itself counts for little yet: from the speed the server knew
			time = since + HANDOVER_TIME;
			limit = HANDOVER_SLACK;
		}
		else
		{
			time = (stamp - m_fStamp) * 0.001;
			float earliest = m_fClockBase - CLOCK_SLACK;
			if (IsSettling(now))
				earliest = m_fFirstBase - SETTLE_SLACK;
			// overtaken on the way (the updates are unreliable). One owner's clock never goes back
			if (stamp <= m_fStamp)
				return R3D_EMoveCheck.SKIP;
			// too far ahead: kept, it would make every later one look old
			if (sample < earliest)
			{
				if (!IsNewClock(sample, now))
					return R3D_EMoveCheck.SKIP;
				time = since;
				resync = true;
			}
			// however long its first updates were held up: it has not flown for longer than it has had the aircraft
			else if (IsSettling(now))
				time = Math.Clamp((now - m_fOwnerSince - m_fOwnTime) * 0.001 + OWNED_SLACK, 0, time);
		}
		// the time that really passed counts in full. More than that by the sender's clock (updates held up before this one)
		// counts at the speed the server knew: what the update says of itself must not buy distance in time nobody saw
		float seen = Math.Min(time, since + BACKLOG);
		float backlog = Math.Max(time - seen, 0);
		float gain = ACCELERATION * Math.Max(seen, since) + BACKLOG_ACCELERATION * backlog;
		float over = Math.Max(m_fOverSpeed - SPEED_DRAIN * since, 0) + Math.Max(speed - known - gain, 0);
		bool tooFast = over > SPEED_STEP;

		float reach;
		if (m_bNewOwner)
			reach = known * SPEED_MARGIN * time + 0.5 * ACCELERATION * since * Math.Min(since, ACCELERATION_TIME) + Math.Max(speed - known, 0) * since;
		else
			reach = Math.Max(speed, known) * SPEED_MARGIN * seen + 0.5 * ACCELERATION * seen * Math.Min(seen, ACCELERATION_TIME)
				+ known * SPEED_MARGIN * backlog + 0.5 * BACKLOG_ACCELERATION * backlog * backlog;
		reach = Math.Min(reach, Math.Max(top, known) * SPEED_MARGIN * time);
		float used = Math.Max(m_fUsed - SLACK_DRAIN * since, 0);
		float moved = vector.Distance(pos, m_vPos);
		if (moved > reach)
			used += moved - reach;
		bool coasting = !m_bPowered && now - m_fRestartAt > COAST_AFTER;
		float energy = Energy(pos, velocity);
		if (coasting && m_fEnergy < 0)
			m_fEnergy = Math.Max(Energy(m_vPos, m_vVel), 0);
		bool climbs = coasting && energy > m_fEnergy + COAST_SLACK + COAST_WIND * Math.Max(speed, known) + COAST_POWER * since;
		if (used > limit || tooFast || climbs)
		{
			float carry = m_fJumpCarry * SPEED_MARGIN * Math.Min((now - m_fJumpAt) * 0.001, JUMP_CARRY);
			// the jump explains another place, not more speed than it had
			bool jumped = m_iJumps > 0 && now <= m_fJumpUntil && vector.Distance(pos, m_vJump) <= m_fJumpRadius + carry
				&& speed <= m_fJumpCarry + SPEED_STEP + ACCELERATION * Math.Min((now - m_fJumpAt) * 0.001, 1);
			// (nor more of it than an engineless thing can have there)
			if (jumped && coasting)
				jumped = energy <= 9.81 * (m_vJump[1] + m_fJumpRadius) + 0.5 * m_fJumpCarry * m_fJumpCarry + COAST_SLACK + COAST_WIND * Math.Max(m_fJumpCarry, 10);
			if (!jumped)
			{
				if (used > limit)
					return Refuse(string.Format("%1 m in %2 s", Math.Round(moved), time));
				if (tooFast)
					return Refuse(string.Format("from %1 to %2 m/s in %3 s", Math.Round(known), Math.Round(speed), time));
				return Refuse(string.Format("climbs or speeds up without an engine: %1 J/kg more", Math.Round(energy - m_fEnergy)));
			}
			// used up by the jump itself: an update that happens to be near the place says nothing about whether the move has
			// reached the owner
			m_iJumps--;
			used = 0;
			over = 0;
			m_fEnergy = Math.Max(energy, 0);
		}
		if (coasting)
			m_fEnergy = Math.Max(Math.Min(m_fEnergy + COAST_POWER * since, energy), 0);
		else
			m_fEnergy = -1;

		if (newClock)
		{
			m_fClockBase = sample;
			m_fFirstBase = sample;
			m_fSettledAt = now + SETTLE_TIME;
			m_iSettle = SETTLE_UPDATES;
			m_fDrift = 0;
		}
		else if (resync)
		{
			// (no new settling time: that is for an owner's first updates, and is more generous)
			m_fClockBase = sample;
			m_fFirstBase = sample;
			m_fSettledAt = now;
			m_iSettle = 0;
			m_fDrift = 0;
			m_fResyncAt = now;
		}
		else if (IsSettling(now))
			m_fClockBase = Math.Max(Math.Min(sample, m_fClockBase), m_fFirstBase - SETTLE_SLACK);
		else if (sample < m_fClockBase)
		{
			m_fDrift += CLOCK_DRIFT * since * 1000;
			if (m_fDrift >= DRIFT_STEP)
			{
				m_fClockBase = Math.Max(sample, m_fClockBase - m_fDrift);
				m_fDrift = 0;
			}
		}
		else
			m_fDrift = 0;
		if (!newClock)
			m_fOwnTime += time * 1000;
		m_vPos = pos;
		m_vVel = velocity;
		m_fStamp = stamp;
		m_fAt = now;
		m_fUsed = Math.Min(used, SLACK);
		m_fOverSpeed = over;
		m_bNewOwner = false;
		m_fOddSince = -1;
		if (m_iSettle > 0)
			m_iSettle--;
		return R3D_EMoveCheck.ACCEPT;
	}
}
