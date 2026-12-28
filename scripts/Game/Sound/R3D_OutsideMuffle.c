//! How much the local listener is shut off from the sounds outside: 0 in the open, up to 1 in a closed cockpit.
//! It is one world wide sound signal on each player's own machine, so a player standing beside the aircraft still hears
//! the full sound while its pilot hears it muffled. A sound project reads it through
//! Sounds/_SharedData/Signals/R3D_OutsideMuffle.sig as the wet amount of a low-pass filter. While nobody sets it, it is
//! 0 and the sounds are as recorded.
class R3D_OutsideMuffle
{
	protected static const string SIGNAL = "R3D_OutsideMuffle";
	protected static IEntity s_Aircraft;	// the aircraft whose cockpit the listener sits in
	protected static float s_fAmount;

	//! Every frame from the aircraft's sound component. inside: the local player looks out of its cockpit.
	static void Listen(IEntity aircraft, bool inside, float amount)
	{
		if (!inside && s_Aircraft != aircraft)
			return;		// somebody else's aircraft
		GameSignalsManager signals = GetGame().GetSignalsManager();
		if (!signals)
			return;
		if (inside)
		{
			s_Aircraft = aircraft;
		}
		else
		{
			s_Aircraft = null;
			amount = 0;
		}
		s_fAmount = Math.Clamp(amount, 0, 1);
		signals.SetSignalValue(signals.AddOrFindSignal(SIGNAL, 0), s_fAmount);
	}

	//! How much this aircraft's own sounds are muffled for a listener who sits in another one. For an aircraft that has
	//! filters of its own for its cabin, in place of the world wide signal in its sound project.
	static float FromOtherAircraft(IEntity source)
	{
		if (!s_Aircraft || s_Aircraft == source)
			return 0;
		return s_fAmount;
	}

	//! The local player sits somewhere in this aircraft, on any of its seats, and looks out of their own eyes. Not while
	//! they get in or out.
	static bool IsLocalPlayerInside(IEntity aircraft)
	{
		IEntity me = SCR_PlayerController.GetLocalControlledEntity();
		if (!me)
			return false;
		CompartmentAccessComponent access = CompartmentAccessComponent.Cast(me.FindComponent(CompartmentAccessComponent));
		if (!access || access.IsGettingIn() || access.IsGettingOut())
			return false;
		BaseCompartmentSlot slot = access.GetCompartment();
		if (!slot || SCR_EntityHelper.GetMainParent(slot.GetOwner(), true) != aircraft)
			return false;
		CameraHandlerComponent cam = CameraHandlerComponent.Cast(me.FindComponent(CameraHandlerComponent));
		return !cam || !cam.IsInThirdPerson();
	}

	//! AudioSystem.PlayEvent for a sound that has no entity of its own: such a sound does not see world wide signals, so
	//! it gets the listener's value as it starts
	static AudioHandle PlayEvent(ResourceName project, string soundEvent, vector transform[4])
	{
		float amount = 0;
		if (s_Aircraft)
			amount = s_fAmount;
		array<string> names = {SIGNAL};
		array<float> values = {amount};
		return AudioSystem.PlayEvent(project, soundEvent, transform, names, values);
	}
}
