//! Arma Reforger: a real throttle lever (joystick or throttle axis, action R3D_AirplaneThrottleLever) next to the buttons
//! that move the throttle up and down.
//! The axis gives a position, not a movement. The lever takes the throttle once it is moved, and lets go again when
//! something else sets the throttle: the buttons, the autopilot, another pilot seat, or reverse thrust at idle. So a lever
//! that stands still, or no lever at all (the action stays at 0), never changes the throttle.
class R3D_ThrottleLever
{
	static const float PICKUP = 0.02;	// share of the lever's travel that takes the throttle (more than a worn lever jitters)
	static const float TAKEOVER = 0.15;	// the same while the autopilot flies: a deliberate push

	static const float SETTLE = 0.5;	// s after taking the seat in which the position is only read: the first values can be 0

	protected float m_fSettleEnd = -1;
	protected bool m_bHasRest;
	protected bool m_bFollowing;
	protected bool m_bAutopilot;
	protected float m_fRest;	// lever position it has to be moved away from
	protected float m_fSet;		// throttle the lever set last

	//! The player let go of the controls: the next position read is the new rest position
	void Reset()
	{
		m_bHasRest = false;
		m_bFollowing = false;
		m_fSettleEnd = -1;
	}

	//! Whether the throttle goes to this lever position (0 idle .. 1 full); now: world time, s
	bool Takes(float lever, float throttle, bool autopilot, float now)
	{
		if (m_fSettleEnd < 0)
			m_fSettleEnd = now + SETTLE;
		if (now < m_fSettleEnd || !m_bHasRest || autopilot != m_bAutopilot || (m_bFollowing && throttle != m_fSet))
		{
			m_bHasRest = true;
			m_bAutopilot = autopilot;
			m_bFollowing = false;
			m_fRest = lever;
			return false;
		}
		if (!m_bFollowing)
		{
			float need = PICKUP;
			if (autopilot)
				need = TAKEOVER;
			if (Math.AbsFloat(lever - m_fRest) < need)
				return false;
		}
		m_bFollowing = true;
		m_bAutopilot = false;	// (a push that got here ends the autopilot)
		m_fSet = lever;
		return true;
	}
}
