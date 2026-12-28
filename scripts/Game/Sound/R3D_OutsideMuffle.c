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
