//! What load factor does to a person's sight and consciousness (Arma Reforger). Numbers only, no engine calls: the same
//! steps run offline in a test. Averages for a relaxed person sitting upright without an anti-G suit, UK CAA report
//! CAP1963 (2020): outer sight gone at 4.1 g, all sight at 4.7 to 4.8 g. An eye without blood flow is blind after 4 to
//! 6 s. For the game the person passes out the moment all sight is gone, for a time drawn anew each time. Holding g for 6 to 12 s raises the limits, a push just before a pull lowers them.
class R3D_PilotGModel
{
	static const float FADE_START = 3.4;		// g where sight starts to go, so that half is left at 4.1 g
	static const float SIGHT_GONE = 4.8;		// g where none is left
	static const float EYE_RESERVE = 5;			// s from full sight to none without supply
	static const float EYE_BACK = 2.5;			// s from none to full
	static const float DAZED_TIME = 15;			// s until sight is quite clear after that
	static const float ADAPT_GAIN = 0.7;		// g the limits rise when g is held
	static const float ADAPT_FROM = 2;			// g that counts as held
	static const float ADAPT_DELAY = 6;			// s until it begins
	static const float ADAPT_RISE = 4;			// s, time constant
	static const float ADAPT_FADE = 15;			// s, time constant, once the pull is over
	static const float PUSH_BELOW = 0.5;		// g that counts as a push; full effect 1.5 g lower
	static const float PUSH_LOSS = 0.5;			// g the limits fall
	static const float PUSH_IN = 5;				// s, time constant
	static const float PUSH_FADE = 8;			// s, time constant
	static const float SMOOTH = 0.2;			// s, time constant on the load factor
	static const float LONGEST_STEP = 0.1;		// s

	protected float m_fProtection;	// g on top of the limits: an anti-G suit, a reclined seat
	protected float m_fEarlier;		// g the fading of sight starts sooner; the g that takes all of it stays
	protected float m_fSlower;		// times as long until sight is gone
	protected float m_fOutShortest;	// s passed out, drawn between these two
	protected float m_fOutLongest;
	protected float m_fG = 1;
	protected float m_fSight = 1;
	protected float m_fAdapt;		// g the limits have moved
	protected float m_fHeld;		// s of g held
	protected float m_fOut;			// s left passed out
	protected float m_fDazed;		// s left dazed

	void R3D_PilotGModel(float protection, float earlier = 0, float slower = 1, float outShortest = 8, float outLongest = 12)
	{
		Set(protection, earlier, slower, outShortest, outLongest);
	}

	//! Other limits from now on
	void Set(float protection, float earlier, float slower, float outShortest, float outLongest)
	{
		m_fProtection = protection;
		m_fEarlier = Math.Max(0, earlier);
		m_fSlower = Math.Max(0.1, slower);
		m_fOutShortest = Math.Max(0, outShortest);
		m_fOutLongest = Math.Max(m_fOutShortest, outLongest);
	}

	void Step(float g, float timeSlice)
	{
		while (timeSlice > LONGEST_STEP)
		{
			SmallStep(g, LONGEST_STEP);
			timeSlice -= LONGEST_STEP;
		}
		SmallStep(g, timeSlice);
	}

	protected void SmallStep(float g, float dt)
	{
		m_fG += (Math.Clamp(g, -5, 12) - m_fG) * Math.Min(1, dt / SMOOTH);
		Adapt(dt);
		float limits = m_fProtection + m_fAdapt;

		if (m_fOut > 0)
		{
			m_fSight = 0;
			m_fOut -= dt;
			if (m_fOut <= 0)
			{
				m_fOut = 0;
				m_fDazed = DAZED_TIME;
			}
			return;
		}
		m_fDazed = Math.Max(0, m_fDazed - dt);

		float sight = Math.Clamp((SIGHT_GONE + limits - m_fG) / (SIGHT_GONE - FADE_START + m_fEarlier), 0, 1);
		if (m_fSight > sight)
			m_fSight = Math.Max(sight, m_fSight - dt / (EYE_RESERVE * m_fSlower));
		else
			m_fSight = Math.Min(sight, m_fSight + dt / EYE_BACK);

		if (m_fSight <= 0)
			m_fOut = Math.RandomFloatInclusive(m_fOutShortest, m_fOutLongest);
	}

	//! The body's own answer moves the limits: up when g is held, down after a push
	protected void Adapt(float dt)
	{
		float target = 0;
		float time = ADAPT_FADE;
		if (m_fG < PUSH_BELOW)
		{
			m_fHeld = 0;
			target = -PUSH_LOSS * Math.Min(1, (PUSH_BELOW - m_fG) / 1.5);
			time = PUSH_IN;
		}
		else if (m_fG > ADAPT_FROM)
		{
			m_fHeld = Math.Min(ADAPT_DELAY, m_fHeld + dt);
			if (m_fHeld < ADAPT_DELAY)
				return;		// too early: it stays as it is
			target = ADAPT_GAIN;
			time = ADAPT_RISE;
		}
		else
		{
			m_fHeld = Math.Max(0, m_fHeld - dt * 0.4);
			if (m_fAdapt < 0)
				time = PUSH_FADE;
		}
		m_fAdapt += (target - m_fAdapt) * Math.Min(1, dt / time);
	}

	//! 1 full sight, about 0.5 the outer field gone, 0 none
	float GetSight()
	{
		return m_fSight;
	}

	//! 0 just come round after passing out, 1 clear
	float GetClear()
	{
		if (m_fOut > 0)
			return 0;
		return 1 - m_fDazed / DAZED_TIME;
	}

	bool IsPassedOut()
	{
		return m_fOut > 0;
	}

	//! Nothing left to show or to remember
	bool IsRested()
	{
		return m_fSight >= 1 && m_fDazed <= 0 && m_fOut <= 0 && Math.AbsFloat(m_fAdapt) < 0.02;
	}
}
