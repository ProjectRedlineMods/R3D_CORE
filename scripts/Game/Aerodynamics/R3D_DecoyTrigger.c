//! Arma Reforger: the key that releases decoy flares (input action R3D_ReleaseDecoys, left Ctrl + left mouse button unless
//! the player changed it). It works with the decoy mode knob on MANUAL and is part of ADM_AirplaneInput, on the machine of
//! the player who flies. The default keys are also the throttle's and the trigger's, so while the knob is on MANUAL:
//! - a click with Ctrl held never fires the weapon, not even if Ctrl is let go before the button;
//! - a trigger that was already held stays the trigger when Ctrl comes later (throttling back while firing);
//! - a short pull on Ctrl for the release does not move the throttle, a longer one goes on throttling back.
//! In the other modes, and in aircraft without flares, Ctrl and the mouse button work as if this did not exist.
class R3D_DecoyTrigger
{
	static const string ACTION = "R3D_ReleaseDecoys";
	static const string ACTION_FIRE = "R3D_VehicleFire";
	static const string ACTION_THROTTLE = "R3D_AirplaneThrust";
	static const float SHORT_PULL = 0.5;	// s the throttle key may be held before the click and still count as part of it
	static const float GAP = 0.15;			// s without input that end a press

	protected R3D_DecoyFlareComponent m_Decoys;
	protected bool m_bPressed;
	protected bool m_bBlocksFire;			// the trigger's press belongs to the flares
	protected float m_fFireLast;			// s, trigger last seen held during that press
	protected bool m_bKeepsThrottle;		// the throttle key's press belongs to the flares
	protected float m_fPullStart = -1;		// s, since when the throttle is pulled back
	protected float m_fPullLast = -1;
	protected float m_fPullLever;			// where the throttle was then

	void R3D_DecoyTrigger(notnull IEntity owner)
	{
		m_Decoys = R3D_DecoyFlareComponent.Cast(owner.FindComponent(R3D_DecoyFlareComponent));
	}

	//------------------------------------------------------------------------------------------------
	protected float Now()
	{
		return GetGame().GetWorld().GetWorldTime() / 1000.0;
	}

	//------------------------------------------------------------------------------------------------
	protected float Read(string action)
	{
		InputManager input = GetGame().GetInputManager();
		if (!input)
			return 0;
		return input.GetActionValue(action);
	}

	//------------------------------------------------------------------------------------------------
	//! Each frame while the player flies, and before every use of the trigger. firing: the player's trigger is held already.
	//! True once per press when the throttle has to go back to lever.
	bool Update(bool firing, out float lever)
	{
		if (!m_Decoys)
			return false;
		float now = Now();
		if (m_bBlocksFire)
		{
			if (Read(ACTION_FIRE) > 0.5)
				m_fFireLast = now;
			else if (now - m_fFireLast > GAP)
				m_bBlocksFire = false;
		}

		bool pressed = Read(ACTION) > 0.5;
		bool begins = pressed && !m_bPressed;
		m_bPressed = pressed;
		if (!begins || m_Decoys.GetMode() != R3D_EDecoyMode.MANUAL || IsMenuOpen())
			return false;

		if (SharesKey(ACTION, ACTION_FIRE))
		{
			if (firing && !m_bBlocksFire)
				return false;	// throttling back with the trigger held
			m_bBlocksFire = true;
			m_fFireLast = now;
		}
		if (!m_Decoys.WhyNotRelease().IsEmpty())
			return false;
		m_Decoys.RequestRelease();

		if (m_fPullStart < 0 || now - m_fPullLast > GAP || now - m_fPullStart > SHORT_PULL || m_bKeepsThrottle || !SharesKey(ACTION, ACTION_THROTTLE))
			return false;
		m_bKeepsThrottle = true;
		lever = m_fPullLever;
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! The trigger's press released flares (or asked for them): the weapon must not fire
	bool BlocksFire()
	{
		return m_bBlocksFire;
	}

	//------------------------------------------------------------------------------------------------
	//! Each input of the throttle keys, before it moves the lever. True: leave the lever alone
	bool KeepsThrottle(float thrust, float lever)
	{
		if (!m_Decoys)
			return false;
		float now = Now();
		if (thrust >= 0)
		{
			// a single frame without the key is no new press
			if (thrust > 0 || now - m_fPullLast > GAP)
			{
				m_fPullStart = -1;
				m_bKeepsThrottle = false;
			}
			return false;
		}
		if (m_fPullStart < 0 || now - m_fPullLast > GAP)
		{
			m_fPullStart = now;
			m_fPullLever = lever;
			m_bKeepsThrottle = false;
		}
		m_fPullLast = now;
		return m_bKeepsThrottle;
	}

	//------------------------------------------------------------------------------------------------
	//! The player gave up the controls
	void Reset()
	{
		m_bPressed = false;
		m_bBlocksFire = false;
		m_bKeepsThrottle = false;
		m_fPullStart = -1;
		m_fPullLast = -1;
	}

	//------------------------------------------------------------------------------------------------
	//! A click in a menu or in the close-up of a cockpit panel is meant for that
	protected bool IsMenuOpen()
	{
		MenuManager menus = GetGame().GetMenuManager();
		return menus && (menus.IsAnyMenuOpen() || menus.IsAnyDialogOpen());
	}

	//------------------------------------------------------------------------------------------------
	//! Whether two actions have a key in common, with the player's own bindings
	static bool SharesKey(string action, string other)
	{
		array<EInputDeviceType> devices = {EInputDeviceType.KEYBOARD, EInputDeviceType.GAMEPAD, EInputDeviceType.JOYSTICK};
		foreach (EInputDeviceType device : devices)
		{
			array<string> keys = {};
			array<string> otherKeys = {};
			array<BaseContainer> filters = {};
			array<BaseContainer> otherFilters = {};
			InputManager input = GetGame().GetInputManager();
			if (!input.GetActionKeybinding(action, keys, filters, device) || !input.GetActionKeybinding(other, otherKeys, otherFilters, device))
				continue;
			foreach (string key : keys)
			{
				// "|" and "+" join keys, a placeholder is none
				if (key.Contains(":") && !key.Contains("placeholder") && otherKeys.Contains(key))
					return true;
			}
		}
		return false;
	}
}
