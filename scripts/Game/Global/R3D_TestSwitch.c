//! Command line switches for tests of the R3D mods (Arma Reforger). A player's machine only has them in the diagnostic
//! build of the game (ENABLE_DIAG); in the released game every one is off there, so no player can change how an aircraft
//! flies with one. A dedicated server always has them: they are its owner's, and the diagnostic server does not define ENABLE_DIAG.
class R3D_TestSwitch
{
	protected static ref map<string, bool> s_mKnown = new map<string, bool>();

	protected static bool IsAvailable()
	{
		#ifdef ENABLE_DIAG
		return true;
		#else
		return System.IsConsoleApp();
		#endif
	}

	static bool IsOn(string name)
	{
		// asked for in every frame by some: the command line does not change, so it is read once for each name
		bool on;
		if (s_mKnown.Find(name, on))
			return on;
		on = IsAvailable() && System.IsCLIParam(name);
		s_mKnown.Set(name, on);
		return on;
	}

	//! The value given with it; false (and value unchanged) without one
	static bool Get(string name, out string value)
	{
		return IsAvailable() && System.GetCLIParam(name, value);
	}
}
