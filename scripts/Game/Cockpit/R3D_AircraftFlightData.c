//------------------------------------------------------------------------------------------------
//! Live flight data of an ADM aircraft for cockpit displays (MFD screens, HUD): speeds, altitudes, attitude, flight
//! path, g, engines and signals, as numbers or as text fields. Text may hold fields in braces, filled by Fill():
//!   {TIME} hh:mm:ss  {IAS} {GS} kt  {ALT} {RALT} ft  {VS} ft/min  {HDG} 000-359  {PITCH} {ROLL} deg  {G} load factor
//!   {RPMn} % of max RPM  {NPn} prop RPM  {BLADEn} blade angle deg  {LOADn} prop load %  {ENGn} RUN/OFF  (n = engine 1..)
//!   {GEAR} DOWN/UP  {FLAPS} flap deflection deg  {PWR} {APU} ON/OFF  {SIG_Name} any vehicle signal
//! A field takes a decimal count after a colon, e.g. {VS:1}.
//! A tape label rounds down to a step and adds an offset, e.g. {IAS@10+20} (IAS 137: 150) or {ALT@100-200}.
//! Call Update() once a frame for the values that need history (G).
class R3D_AircraftFlightData
{
	protected IEntity m_Owner;
	protected SignalsManagerComponent m_Signals;
	protected ADM_AirplaneControllerComponent m_Controller;
	protected ref array<ADM_EngineComponent> m_aEngines = {};
	protected int m_iPowerSignal = -1;
	protected vector m_vLastVelocity;
	protected bool m_bHasLastVelocity;
	protected float m_fG = 1;

	//------------------------------------------------------------------------------------------------
	void R3D_AircraftFlightData(notnull IEntity owner)
	{
		m_Owner = owner;
		m_Signals = SignalsManagerComponent.Cast(owner.FindComponent(SignalsManagerComponent));
		m_Controller = ADM_AirplaneControllerComponent.Cast(owner.FindComponent(ADM_AirplaneControllerComponent));
		array<Managed> engines = {};
		owner.FindComponents(ADM_EngineComponent, engines);
		m_aEngines.Resize(engines.Count());
		foreach (Managed m : engines)
		{
			ADM_EngineComponent e = ADM_EngineComponent.Cast(m);
			int i = e.GetIndex() - 1;
			if (m_aEngines.IsIndexValid(i))
				m_aEngines[i] = e;
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Updates the values that need history; call once a frame
	void Update(float timeSlice)
	{
		vector vel = GetVelocity();
		if (m_bHasLastVelocity && timeSlice > 0.0001)
		{
			// load factor: (acceleration - gravity) along the aircraft's up axis, in g; smoothed
			vector acc = (vel - m_vLastVelocity) / timeSlice;
			vector up = m_Owner.VectorToParent(vector.Up);
			float g = vector.Dot(acc + Vector(0, 9.81, 0), up) / 9.81;
			m_fG += (g - m_fG) * Math.Clamp(timeSlice * 4, 0, 1);
		}
		m_vLastVelocity = vel;
		m_bHasLastVelocity = true;
	}

	//------------------------------------------------------------------------------------------------
	//! World velocity, m/s
	vector GetVelocity()
	{
		Physics ph = m_Owner.GetPhysics();
		if (ph)
			return ph.GetVelocity();
		return vector.Zero;
	}

	//! Load factor, g (1 in level flight)
	float GetG()
	{
		return m_fG;
	}

	SignalsManagerComponent GetSignals()
	{
		return m_Signals;
	}

	ADM_AirplaneControllerComponent GetController()
	{
		return m_Controller;
	}

	//------------------------------------------------------------------------------------------------
	bool HasPower()
	{
		if (!m_Signals)
			return false;
		if (m_iPowerSignal == -1)
			m_iPowerSignal = m_Signals.FindSignal("AircraftIsPowerOn");
		if (m_iPowerSignal == -1)
			return false;
		return m_Signals.GetSignalValue(m_iPowerSignal) > 0.5;
	}

	//------------------------------------------------------------------------------------------------
	//! The text with every {FIELD} or {FIELD:decimals} replaced by its live value
	string Fill(string text)
	{
		int open = text.IndexOf("{");
		if (open == -1)
			return text;
		string result;
		while (open != -1)
		{
			int close = text.IndexOfFrom(open, "}");
			if (close == -1)
				break;
			result += text.Substring(0, open);
			string field = text.Substring(open + 1, close - open - 1);
			int decimals = -1;
			int colon = field.IndexOf(":");
			if (colon != -1)
			{
				decimals = field.Substring(colon + 1, field.Length() - colon - 1).ToInt();
				field = field.Substring(0, colon);
			}
			result += Field(field, decimals);
			text = text.Substring(close + 1, text.Length() - close - 1);
			open = text.IndexOf("{");
		}
		return result + text;
	}

	static string Num(float v, int decimals, int defDecimals)
	{
		if (decimals < 0)
			decimals = defDecimals;
		if (decimals == 0)
		{
			int r = Math.Round(v);	// through int, so a small negative shows "0", not "-0"
			return r.ToString();
		}
		return v.ToString(-1, decimals);
	}

	static string Pad(int v, int width)
	{
		string s = Math.AbsInt(v).ToString();
		while (s.Length() < width)
			s = "0" + s;
		if (v < 0)
			s = "-" + s;
		return s;
	}

	string Field(string f, int decimals)
	{
		// tape label: value rounded down to a step plus an offset, {IAS@10+20}
		int at = f.IndexOf("@");
		if (at != -1)
		{
			string spec = f.Substring(at + 1, f.Length() - at - 1);
			f = f.Substring(0, at);
			float add;
			int sign = spec.IndexOf("+");
			if (sign == -1)
				sign = spec.IndexOf("-");
			if (sign != -1)
			{
				add = spec.Substring(sign, spec.Length() - sign).ToFloat();
				spec = spec.Substring(0, sign);
			}
			float step = Math.Max(spec.ToFloat(), 0.001);
			bool okTape;
			float tv = FieldValue(f, okTape);
			if (!okTape)
				return "?" + f;
			float label = Math.Floor(tv / step) * step + add;
			if (label < 0 && (f == "IAS" || f == "GS" || f == "RALT"))
				return "";
			if (f == "HDG")
				label = Math.Mod(Math.Mod(label, 360) + 360, 360);
			return Num(label, decimals, 0);
		}

		if (f == "TIME")
		{
			ChimeraWorld world = ChimeraWorld.CastFrom(m_Owner.GetWorld());
			if (!world || !world.GetTimeAndWeatherManager())
				return "--:--:--";
			TimeContainer tc = world.GetTimeAndWeatherManager().GetTime();
			return Pad(tc.m_iHours, 2) + ":" + Pad(tc.m_iMinutes, 2) + ":" + Pad(tc.m_iSeconds, 2);
		}
		if (f == "HDG")
		{
			bool okHdg;
			int hdg = Math.Round(FieldValue(f, okHdg));
			return Pad(hdg % 360, 3);
		}
		if (f == "GEAR")
		{
			if (m_Controller && !m_Controller.IsGearDeployed())
				return "UP";
			return "DOWN";
		}
		if (f == "PWR")
			return OnOff(m_Controller && m_Controller.GetPowerStatus());
		if (f == "APU")
			return OnOff(m_Controller && m_Controller.GetAPUStatus());
		if (f.StartsWith("ENG") && f.Length() > 3)
		{
			int ei = f.Substring(3, f.Length() - 3).ToInt() - 1;
			if (!m_aEngines.IsIndexValid(ei) || !m_aEngines[ei])
				return "--";
			if (m_aEngines[ei].GetEngineStatus())
				return "RUN";
			return "OFF";
		}

		bool ok;
		float v = FieldValue(f, ok);
		if (!ok)
		{
			int kindUnused;
			if (EngineIndex(f, kindUnused) != -2)
				return "--";	// engine field of a missing engine
			return "?" + f;
		}
		int def = 0;
		if (f == "PITCH" || f == "ROLL" || f.StartsWith("BLADE"))
			def = 1;
		return Num(v, decimals, def);
	}

	//! Engine index (0-based) of a per engine field such as RPM2, -1 if that engine is missing, -2 if not an engine field
	int EngineIndex(string f, out int kind)
	{
		string names[4] = {"RPM", "NP", "BLADE", "LOAD"};
		for (int k = 0; k < 4; k++)
		{
			string n = names[k];
			if (!f.StartsWith(n) || f.Length() == n.Length())
				continue;
			kind = k;
			int idx = f.Substring(n.Length(), f.Length() - n.Length()).ToInt() - 1;
			if (!m_aEngines.IsIndexValid(idx) || !m_aEngines[idx])
				return -1;
			return idx;
		}
		return -2;
	}

	//------------------------------------------------------------------------------------------------
	//! Numeric value of a field (see R3D_MFDLine); ok false for unknown or text only fields
	float FieldValue(string f, out bool ok)
	{
		ok = true;
		Physics ph = m_Owner.GetPhysics();
		vector vel;
		if (ph)
			vel = ph.GetVelocity();

		if (f == "IAS")
			return vel.Length() * 1.943844;
		if (f == "GS")
			return Vector(vel[0], 0, vel[2]).Length() * 1.943844;
		if (f == "G")
			return m_fG;
		if (f == "ALT")
			return m_Owner.GetOrigin()[1] * 3.28084;
		if (f == "RALT")
		{
			vector o = m_Owner.GetOrigin();
			return (o[1] - m_Owner.GetWorld().GetSurfaceY(o[0], o[2])) * 3.28084;
		}
		if (f == "VS")
			return vel[1] * 196.8504;
		if (f == "HDG")
		{
			float hdg = m_Owner.GetYawPitchRoll()[0];
			return Math.Mod(Math.Mod(hdg, 360) + 360, 360);
		}
		if (f == "PITCH")
			return m_Owner.GetYawPitchRoll()[1];
		if (f == "ROLL")
			return m_Owner.GetYawPitchRoll()[2];
		if (f == "FLAPS")
			return SignalValue("FlapDeflection");
		if (f.StartsWith("SIG_"))
			return SignalValue(f.Substring(4, f.Length() - 4));

		int kind;
		int idx = EngineIndex(f, kind);
		if (idx >= 0)
		{
			ADM_EngineComponent e = m_aEngines[idx];
			switch (kind)
			{
				case 0: return 100 * e.GetRPM() / Math.Max(e.GetMaxRPM(), 1);
				case 1: return e.GetRPM();
				case 2: return e.GetPitch();
				case 3: return 100 * e.GetPropLoad();
			}
		}
		ok = false;
		return 0;
	}

	protected string OnOff(bool on)
	{
		if (on)
			return "ON";
		return "OFF";
	}

	float SignalValue(string name)
	{
		if (!m_Signals)
			return 0;
		int i = m_Signals.FindSignal(name);
		if (i == -1)
			return 0;
		return m_Signals.GetSignalValue(i);
	}
}
