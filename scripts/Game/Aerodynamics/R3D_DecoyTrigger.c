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
	static const float GAP = 0.15;			// s without any word from the throttle key that end its press
	static const int OFF_FRAMES = 2;		// frames a key is seen up before it counts as let go: one may be a gap in the input

	protected R3D_DecoyFlareComponent m_Decoys;
	protected bool m_bPressed;
	protected bool m_bFireHeld;				// the trigger is held, since before the flare key
	protected int m_iFireOff;				// frames it was seen up
	protected float m_fFrame = -1;			// s, the frame it was last looked at
	protected bool m_bBlocksFire;			// the trigger's press belongs to the flares
	protected bool m_bKeepsThrottle;		// the throttle key's press belongs to the flares
	protected int m_iPullOff;				// times in a row the throttle key was seen up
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
	//! Each frame while the player flies, and before every use of the trigger. True once per press when the throttle has to
	//! go back to lever.
	bool Update(out float lever)
	{
		if (!m_Decoys)
			return false;
		bool wasFiring = m_bFireHeld;
		WatchFire();

		bool pressed = Read(ACTION) > 0.5;
		bool begins = pressed && !m_bPressed;
		m_bPressed = pressed;
		if (!begins || m_Decoys.GetMode() != R3D_EDecoyMode.MANUAL || IsMenuOpen())
			return false;

		if (wasFiring && !m_bBlocksFire)
		{
			// throttling back with the trigger held; a flare button of its own on a stick works beside the trigger
			if (SharesKey(ACTION, ACTION_FIRE, UsedDevice()))
				return false;
		}
		else if (SharesKey(ACTION, ACTION_FIRE))
		{
			m_bBlocksFire = true;
			m_iFireOff = 0;
		}

		if (m_Decoys.WhyNotRelease().IsEmpty())
			m_Decoys.RequestRelease();

		float now = Now();
		if (m_fPullStart < 0 || now - m_fPullLast > GAP || now - m_fPullStart > SHORT_PULL || m_bKeepsThrottle || !SharesKey(ACTION, ACTION_THROTTLE))
			return false;
		m_bKeepsThrottle = true;
		lever = m_fPullLever;
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Once a frame: whether the trigger is held, and whether the press that belongs to the flares is over
	protected void WatchFire()
	{
		if (Read(ACTION_FIRE) > 0.5)
		{
			m_bFireHeld = true;
			m_iFireOff = 0;
			return;
		}
		float now = Now();
		if (now == m_fFrame)
			return;
		m_fFrame = now;
		m_iFireOff++;
		if (m_iFireOff < OFF_FRAMES)
			return;
		m_bFireHeld = false;
		m_bBlocksFire = false;
	}

	//------------------------------------------------------------------------------------------------
	//! The trigger's press released flares (or asked for them): the weapon must not fire
	bool BlocksFire()
	{
		return m_bBlocksFire;
	}

	//------------------------------------------------------------------------------------------------
	//! Each input of the throttle keys, before it moves the lever. True: leave the lever, and the autopilot, alone
	bool KeepsThrottle(float thrust, float lever, bool autopilot)
	{
		if (!m_Decoys)
			return false;
		float now = Now();
		if (thrust >= 0)
		{
			m_iPullOff++;
			if (thrust > 0 || m_iPullOff >= OFF_FRAMES || now - m_fPullLast > GAP)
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
		m_iPullOff = 0;
		if (m_bKeepsThrottle)
			return true;
		// a short pull may still become a click for the flares: it must not have taken the autopilot off by then
		return autopilot && now - m_fPullStart < SHORT_PULL && m_Decoys.GetMode() == R3D_EDecoyMode.MANUAL && SharesKey(ACTION, ACTION_THROTTLE);
	}

	//------------------------------------------------------------------------------------------------
	//! The player gave up the controls
	void Reset()
	{
		m_bPressed = false;
		m_bFireHeld = false;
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
	//! What the player used last: GAMEPAD, JOYSTICK, or KEYBOARD, which is the mouse too
	protected EInputDeviceType UsedDevice()
	{
		EInputDeviceType device = GetGame().GetInputManager().GetLastUsedInputDevice();
		if (device == EInputDeviceType.GAMEPAD || device == EInputDeviceType.JOYSTICK)
			return device;
		return EInputDeviceType.KEYBOARD;
	}

	//------------------------------------------------------------------------------------------------
	//! Whether two actions have a key in common, with the player's own bindings, on one device or on any
	static bool SharesKey(string action, string other, EInputDeviceType only = EInputDeviceType.INVALID)
	{
		array<EInputDeviceType> devices = {EInputDeviceType.KEYBOARD, EInputDeviceType.GAMEPAD, EInputDeviceType.JOYSTICK};
		foreach (EInputDeviceType device : devices)
		{
			if (only != EInputDeviceType.INVALID && device != only)
				continue;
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
