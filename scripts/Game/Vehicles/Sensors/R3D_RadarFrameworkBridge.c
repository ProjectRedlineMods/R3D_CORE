//! Warnings from mods built on Radar Development Framework (Workshop 6892AB0669DF29AA). It has its own warning list, open to
//! other mods through RDF_RadarSensor.CollectRwrThreats(victim, list). Called by name, so Core needs neither that mod
//! nor a dependency on it; without it this does nothing.
class R3D_RadarFrameworkBridge
{
	protected static bool s_bLooked;
	protected static ref Managed s_Sensor;
	protected static int s_iSource = -1;
	protected static int s_iLevel = -1;
	protected static ref Managed s_List;	// an array of its own type: it takes no other (@: the engine's name for ref)

	//! Is that framework loaded, with the calls this uses?
	static bool IsThere()
	{
		if (s_bLooked)
			return s_Sensor != null;
		s_bLooked = true;
		typename sensor = "RDF_RadarSensor".ToType();
		typename threat = "RDF_RadarRwrThreat".ToType();
		if (!sensor || !threat)
			return false;
		for (int i = threat.GetVariableCount() - 1; i >= 0; i--)
		{
			if (threat.GetVariableName(i) == "m_Source")
				s_iSource = i;
			else if (threat.GetVariableName(i) == "m_Level")
				s_iLevel = i;
		}
		typename list = "array<@RDF_RadarRwrThreat>".ToType();
		if (list)
			s_List = list.Spawn();
		if (s_iSource != -1 && s_iLevel != -1 && s_List)
			s_Sensor = sensor.Spawn();
		Print("R3D_RadarFrameworkBridge: Radar Development Framework found, warnings " + (s_Sensor != null), LogLevel.NORMAL);
		return s_Sensor != null;
	}

	//! Server: pass its warnings about this aircraft on
	static void Read(IEntity aircraft)
	{
		if (!IsThere())
			return;
		ScriptModule scripts = GetGame().GetScriptModule();
		int count;
		scripts.Call(s_List, "Clear", false, null);	// one list for every aircraft
		if (!scripts.Call(s_Sensor, "CollectRwrThreats", false, count, aircraft, s_List) || !scripts.Call(s_List, "Count", false, count))
			return;
		for (int i = 0; i < count; i++)
		{
			Managed threat;
			scripts.Call(s_List, "Get", false, threat, i);
			if (!threat)
				continue;
			IEntity source;
			int level;
			threat.Type().GetVariableValue(threat, s_iSource, source);
			threat.Type().GetVariableValue(threat, s_iLevel, level);
			// its levels: 1 search, 2 track, 3 lock, as in R3D_ERadarWarning
			if (source && level >= R3D_ERadarWarning.SEARCH && level <= R3D_ERadarWarning.LOCK)
				R3D_RadarWarning.Report(aircraft, source, level, -1, 1.5);
		}
	}
}
