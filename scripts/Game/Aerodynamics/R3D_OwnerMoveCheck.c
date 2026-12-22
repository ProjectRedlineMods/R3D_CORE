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
	static const float STALE_RESET = 2000;		// ms without an accepted update after which older sender times may be a new clock,
	static const float STALE_STEADY = 1000;		// ... if they keep running with the server's for this long (a late one does not)
	static const float SPEED_MARGIN = 1.2;
	static const float ACCELERATION = 60;		// m/s2 it may have gained and lost again between two updates
	static const float ACCELERATION_TIME = 2;	// s it can keep that up
	static const float SLACK = 60;				// m of unexplained movement in all ...
	static const float SLACK_DRAIN = 20;		// ... of which this much is forgotten a second
	static const float HANDOVER_SLACK = 150;	// m for the first update of a new owner, whose copy was a little elsewhere
	static const float HANDOVER_TIME = 2;		// s the same
	static const float MAX_TURN = 60;			// rad/s
	static const float UPDATE_RATE = 40;		// updates a second passed on (an owner sends 15-20) ...
	static const float UPDATE_BURST = 120;		// ... and this many at once after a hold-up on the way
	static const float JUMP_RADIUS = 150;		// m around the place given to AllowJump
	static const float JUMP_TIME = 10000;		// ms it stays allowed

	float m_fMaxSpeed = 500;	// m/s
	string m_sWhy;				// why the last update was refused

	protected vector m_vPos;			// last accepted
	protected vector m_vVel;
	protected float m_fStamp;			// ms, sender's time
	protected float m_fAt;				// ms, server's time
	protected float m_fClockBase;		// ms, server's time minus sender's
	protected float m_fDrift;			// ms the reference is still to follow
	protected float m_fOldStamp = -1;	// ms, sender's time of the first of a run of older updates; -1: none
	protected float m_fOldAt;			// ms, server's time of it
	protected bool m_bNewOwner = true;	// nothing accepted from this owner yet
	protected float m_fUsed;			// m of SLACK in use
	protected float m_fTokens = UPDATE_BURST;
	protected float m_fTokensAt;
	protected vector m_vJump;
	protected float m_fJumpAt;
	protected float m_fJumpUntil = -1;

	//! The server knows where it is (it simulates it, or carries it): the next owner starts from here
	void Restart(vector pos, vector velocity, float now)
	{
		m_vPos = pos;
		m_vVel = velocity;
		m_fAt = now;
		m_fUsed = 0;
		m_fJumpUntil = -1;
		NewOwner();
	}

	//! Another client simulates it now: its clock is a different one
	void NewOwner()
	{
		m_bNewOwner = true;
		m_fOldStamp = -1;
	}

	//! The server has told the owner to move it there (game master): the owner's updates may jump to it once
	void AllowJump(vector pos, float now)
	{
		m_vJump = pos;
		m_fJumpAt = now;
		m_fJumpUntil = now + JUMP_TIME;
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
		if (speed > m_fMaxSpeed)
			return Refuse(string.Format("speed %1 m/s", Math.Round(speed)));
		// a wreck can tumble like this for a moment: not shown to anyone, and no reason to put it back
		if (angularVelocity.Length() > MAX_TURN)
			return R3D_EMoveCheck.SKIP;

		float since = Math.Max((now - m_fAt) * 0.001, 0);
		float sample = now - stamp;
		float time;			// s between the last accepted update and this one
		float limit = SLACK;
		bool newClock = m_bNewOwner;
		if (m_bNewOwner)
		{
			time = since + HANDOVER_TIME;
			limit = HANDOVER_SLACK;
		}
		else if (stamp <= m_fStamp)
		{
			// overtaken on the way (the updates are unreliable), unless nothing newer has come for a while
			if (since * 1000 < STALE_RESET)
				return R3D_EMoveCheck.SKIP;
			// one that was held up looks the same as a new clock, but a new clock goes on running
			if (m_fOldStamp < 0 || stamp < m_fOldStamp || Math.AbsFloat((stamp - m_fOldStamp) - (now - m_fOldAt)) > STALE_STEADY * 0.5)
			{
				m_fOldStamp = stamp;
				m_fOldAt = now;
				return R3D_EMoveCheck.SKIP;
			}
			if (now - m_fOldAt < STALE_STEADY)
				return R3D_EMoveCheck.SKIP;
			time = since;
			newClock = true;
		}
		else
		{
			time = (stamp - m_fStamp) * 0.001;
			if (sample < m_fClockBase - CLOCK_SLACK)
				time = Math.Min(time, since);
		}

		float reach = Math.Max(speed, m_vVel.Length()) * SPEED_MARGIN * time + 0.5 * ACCELERATION * time * Math.Min(time, ACCELERATION_TIME);
		reach = Math.Min(reach, m_fMaxSpeed * SPEED_MARGIN * time);
		float used = Math.Max(m_fUsed - SLACK_DRAIN * since, 0);
		float moved = vector.Distance(pos, m_vPos);
		if (moved > reach)
			used += moved - reach;
		if (used > limit)
		{
			if (now > m_fJumpUntil || vector.Distance(pos, m_vJump) > JUMP_RADIUS + speed * SPEED_MARGIN * (now - m_fJumpAt) * 0.001)
				return Refuse(string.Format("%1 m in %2 s", Math.Round(moved), time));
			m_fJumpUntil = -1;
			used = 0;
		}

		if (newClock)
		{
			m_fClockBase = sample;
			m_fDrift = 0;
		}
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
		m_fOldStamp = -1;
		m_vPos = pos;
		m_vVel = velocity;
		m_fStamp = stamp;
		m_fAt = now;
		m_fUsed = Math.Min(used, SLACK);
		m_bNewOwner = false;
		return R3D_EMoveCheck.ACCEPT;
	}
}
