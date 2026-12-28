//! One projectile being watched
class R3D_IncomingRound
{
	IEntity m_Round;
	vector m_vPosition;
	vector m_vVelocity;
	float m_fTime;
	float m_fPause;		//!< between the last two looks, s
	int m_iSamples;
	int m_iHoming;		//!< looks in a row that found it steering towards the aircraft
	bool m_bNear;		//!< still found by the search
	bool m_bOwn;		//!< was carried by the aircraft that is watching
}

//! Server: finds guided projectiles on their way to one aircraft, whichever mod they come from. It needs nothing from that
//! mod: only rounds that fly on the game's own MissileMoveComponent, and how they move. A round counts when it steers (its
//! path bends or holds up in a way free fall does not) and is heading for the aircraft, two looks in a row. An unguided
//! rocket falls freely, so it does not count. Nor does a store still on any aircraft, or one of its own after the release:
//! on the rail it holds up like a round that steers.
class R3D_IncomingWatch
{
	protected static const float SEARCH_TIME = 0.5;		// seconds between searches for new rounds
	protected static const float LOOK_TIME = 0.2;		// shortest time between two looks, for a steady reading
	protected static const float LONG_PAUSE = 1;		// after a longer one the looks start anew
	protected static const float STEERING = 3;			// m/s2 across its path, free fall taken off
	protected static const float BOOST = 150;			// m/s2 along its path: the motor pushes too hard for a clean reading
	protected static const float MISS_SHARE = 0.2;		// passes within this share of its distance from the aircraft
	protected static const float MIN_SPEED = 60;		// m/s
	protected static const float LONGEST = 40;			// seconds until it arrives

	protected IEntity m_Aircraft;
	protected ref array<ref R3D_IncomingRound> m_aRounds = {};
	protected float m_fNextSearch;

	void R3D_IncomingWatch(IEntity aircraft)
	{
		m_Aircraft = aircraft;
	}

	//! Forget every round, after a pause in the looks
	void Reset()
	{
		m_aRounds.Clear();
		m_fNextSearch = 0;
	}

	protected bool m_bReport = true;

	//! Call a few times a second. Reports to the aircraft's receiver, unless report is false.
	void Look(float now, float range, bool report = true)
	{
		m_bReport = report;
		if (!m_Aircraft)
			return;
		if (now >= m_fNextSearch)
		{
			m_fNextSearch = now + SEARCH_TIME;
			foreach (R3D_IncomingRound known : m_aRounds)
			{
				known.m_bNear = false;
			}
			m_Aircraft.GetWorld().QueryEntitiesBySphere(m_Aircraft.GetOrigin(), range, AddRound, null, EQueryEntitiesFlags.DYNAMIC);
			for (int i = m_aRounds.Count() - 1; i >= 0; i--)
			{
				if (!m_aRounds[i].m_Round || !m_aRounds[i].m_bNear)
					m_aRounds.Remove(i);
			}
		}
		foreach (R3D_IncomingRound round : m_aRounds)
		{
			if (round.m_Round && now - round.m_fTime >= LOOK_TIME)
				LookAt(round, now);
		}
	}

	//! The rounds that steer towards the aircraft now
	void GetHoming(notnull array<IEntity> rounds)
	{
		foreach (R3D_IncomingRound round : m_aRounds)
		{
			if (round.m_Round && round.m_iHoming >= 2)
				rounds.Insert(round.m_Round);
		}
	}

	protected bool AddRound(IEntity e)
	{
		if (!e.FindComponent(MissileMoveComponent))
			return true;
		foreach (R3D_IncomingRound known : m_aRounds)
		{
			if (known.m_Round == e)
			{
				known.m_bNear = true;
				return true;
			}
		}
		R3D_IncomingRound round = new R3D_IncomingRound();
		round.m_Round = e;
		round.m_bNear = true;
		round.m_vPosition = e.GetOrigin();
		round.m_fTime = GetGame().GetWorld().GetWorldTime() * 0.001;
		m_aRounds.Insert(round);
		return true;
	}

	//! From its places only: a mod may move it in its own way
	protected void LookAt(R3D_IncomingRound round, float now)
	{
		float dt = now - round.m_fTime;
		vector pos = round.m_Round.GetOrigin();
		bool carried = round.m_Round.GetParent() != null;
		if (carried && round.m_Round.GetRootParent() == m_Aircraft.GetRootParent())
			round.m_bOwn = true;
		if (carried || round.m_bOwn || dt > LONG_PAUSE)
		{
			round.m_vPosition = pos;
			round.m_fTime = now;
			round.m_iSamples = 0;
			round.m_iHoming = 0;
			return;
		}
		vector vel = (pos - round.m_vPosition) * (1 / dt);
		// each velocity is that of the middle of its pause, so they lie half of both pauses apart
		vector turn = (vel - round.m_vVelocity) * (2 / (dt + round.m_fPause));
		round.m_fPause = dt;
		round.m_vPosition = pos;
		round.m_vVelocity = vel;
		round.m_fTime = now;
		round.m_iSamples++;
		if (round.m_iSamples < 2)
			return;

		float speed = vel.Length();
		if (speed < MIN_SPEED || !IsSteering(turn, vel * (1 / speed)) || !IsComing(pos, vel))
		{
			round.m_iHoming = 0;
			return;
		}
		round.m_iHoming++;
		if (m_bReport && round.m_iHoming >= 2)
			R3D_RadarWarning.Report(m_Aircraft, round.m_Round, R3D_ERadarWarning.INCOMING, -1, 1);
	}

	protected bool IsSteering(vector turn, vector dir)
	{
		turn[1] = turn[1] + 9.81;
		float along = vector.Dot(turn, dir);
		if (Math.AbsFloat(along) > BOOST)
			return false;
		vector across = turn - dir * along;
		return across.Length() > STEERING;
	}

	protected bool IsComing(vector pos, vector vel)
	{
		Physics ph = m_Aircraft.GetPhysics();
		if (ph)
			vel = vel - ph.GetVelocity();
		vector to = R3D_RadarTargets.GetCentre(m_Aircraft) - pos;
		float speedSq = vel.LengthSq();
		if (speedSq < 1)
			return false;
		float arrives = vector.Dot(to, vel) / speedSq;
		if (arrives < 0 || arrives > LONGEST)
			return false;
		return vector.Distance(to, vel * arrives) < Math.Max(to.Length() * MISS_SHARE, 30);
	}
}
