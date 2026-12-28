//------------------------------------------------------------------------------------------------
//! Live flight data of an ADM aircraft for cockpit displays (MFD screens, HUD): speeds, altitudes, attitude, flight
//! path, g, engines and signals, as numbers or as text fields. Text may hold fields in braces, filled by Fill():
//!   {TIME} hh:mm:ss  {IAS} {GS} kt  {ALT} {RALT} ft  {VS} ft/min  {HDG} 000-359  {PITCH} {ROLL} deg  {G} load factor
//!   {RPMn} % of max RPM  {NPn} prop RPM  {BLADEn} blade angle deg  {LOADn} prop load %  {ENGn} RUN/OFF  (n = engine 1..)
//!   {GEAR} DOWN/UP  {FLAPS} flap deflection deg  {PWR} {APU} ON/OFF  {SIG_Name} any vehicle signal
//!   {FUELn} fuel in tank n (1.., in the order of the fuel manager), {FUEL} in all tanks, lb;  {FUELKGn} {FUELKG} the same in kg
//!   {TRIMPITCH} {TRIMROLL} {TRIMYAW} trim in % of its limit, positive nose up, roll right, nose right
//!   {KMH} km/h  {ALTM} {RALTM} m  {VSMS} m/s  {ACC} acceleration along the nose, m/s2
//!   {AIMRNG} m  {AIMRNG_KM} km  {AIMRNG_HM} hundreds of metres: range to the gun pipper's impact point (R3D_HUDGunPipper;
//!   no value while it has none)
//!   {GRID} map grid of the aircraft, x and z in tens of metres ("0610 2606")
//!   other fields: asked from the aircraft's R3D_MFDTextComponent systems (e.g. a navigation computer's {INS_1})
//!   {TAWS} terrain warning text (PULL UP, TERRAIN, SINK RATE, FLY UP or empty; R3D_TerrainAwarenessComponent)
//!   {RALT} uses the terrain awareness system's down ray when the aircraft has one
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
	protected float m_fAcc;
	protected float m_fAimRange = -1;
	protected ref array<R3D_MFDTextComponent> m_aTextSystems;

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
			float along = vector.Dot(acc, m_Owner.VectorToParent(vector.Forward));
			m_fAcc += (along - m_fAcc) * Math.Clamp(timeSlice * 3, 0, 1);
		}
		m_vLastVelocity = vel;
		m_bHasLastVelocity = true;
	}

	//! Call when Update() resumes after a pause: the velocity kept from before the pause would otherwise be read as
	//! one frame's change (a spike in G and acceleration)
	void ResetHistory()
	{
		m_bHasLastVelocity = false;
		m_fG = 1;
		m_fAcc = 0;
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

	//! Range to the gun pipper's impact point, metres (R3D_HUDGunPipper sets it each frame; -1: none)
	void SetAimRange(float metres)
	{
		m_fAimRange = metres;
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
		// the controller's power switch is replicated to every machine; the signal is for aircraft without one
		if (m_Controller)
			return m_Controller.GetPowerStatus();
		if (!m_Signals)
			return false;
		if (m_iPowerSignal == -1)
			m_iPowerSignal = m_Signals.FindSignal("AircraftIsPowerOn");
		if (m_iPowerSignal == -1)
			return false;
		return m_Signals.GetSignalValue(m_iPowerSignal) > 0.5;
	}

	//------------------------------------------------------------------------------------------------
	//! The text with every {FIELD} or {FIELD:decimals} replaced by its live value. Parses the text on every call: for
	//! text filled repeatedly, parse it once with R3D_FlightText.Parse and fill that instead
	string Fill(string text)
	{
		R3D_FlightText parsed = R3D_FlightText.Parse(text);
		if (parsed.m_bBlink)
			return "!" + FillParsed(parsed);	// as given: the blink mark is the caller's
		return FillParsed(parsed);
	}

	//! A parsed text (R3D_FlightText.Parse) with its fields replaced by their live values
	string FillParsed(R3D_FlightText t)
	{
		int n = t.m_aField.Count();
		if (n == 0)
			return t.m_sTail;
		string result;
		for (int i = 0; i < n; i++)
		{
			result += t.m_aLiteral[i];
			if (t.m_aStep[i] > 0)
				result += Tape(t.m_aField[i], t.m_aStep[i], t.m_aAdd[i], t.m_aDecimals[i]);
			else
				result += Field(t.m_aField[i], t.m_aDecimals[i]);
		}
		return result + t.m_sTail;
	}

	//! Tape label: the field's value rounded down to a step, plus an offset
	string Tape(string f, float step, float add, int decimals)
	{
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

	//! Map grid of a position: x and z in tens of metres, "0610 2606"
	static string Grid(vector p)
	{
		return Pad(Math.Floor(p[0] / 10), 4) + " " + Pad(Math.Floor(p[2] / 10), 4);
	}

	//! A field one of the aircraft's R3D_MFDTextComponent systems supplies
	protected bool SystemField(string f, out string text)
	{
		if (!m_aTextSystems)
		{
			m_aTextSystems = {};
			array<Managed> found = {};
			m_Owner.FindComponents(R3D_MFDTextComponent, found);
			foreach (Managed m : found)
			{
				R3D_MFDTextComponent c = R3D_MFDTextComponent.Cast(m);
				if (c)
					m_aTextSystems.Insert(c);
			}
		}
		foreach (R3D_MFDTextComponent sys : m_aTextSystems)
		{
			if (sys && sys.TextField(f, text))
				return true;
		}
		return false;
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
			float step, add;
			string name = R3D_FlightText.SplitTape(f, at, step, add);
			return Tape(name, step, add, decimals);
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
		if (f == "GRID")
			return Grid(m_Owner.GetOrigin());
		string systemText;
		if (SystemField(f, systemText))
			return systemText;
		if (f == "GEAR")
		{
			if (m_Controller && !m_Controller.IsGearDeployed())
				return "UP";
			return "DOWN";
		}
		if (f == "TAWS")
		{
			if (!HasSignal("TAWSState"))
				return "";
			int st = Math.Round(SignalValue("TAWSState"));
			return R3D_TerrainAwarenessComponent.StateText(st);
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

	protected ADM_AirplaneInput m_Input;

	protected float Trim(ADM_InputType type)
	{
		if (!m_Input)
			m_Input = ADM_AirplaneInput.Cast(m_Owner.FindComponent(ADM_AirplaneInput));
		if (!m_Input)
			return 0;
		return m_Input.GetTrim(type) * 100;
	}

	protected const float KG_PER_LITRE = 0.8;	// jet fuel, as R3D_AircraftMassComponent
	protected SCR_FuelManagerComponent m_FuelManager;
	protected ref array<BaseFuelNode> m_aFuelNodes;

	//! Litres in the tank whose number stands after the first "from" letters of the field, in all tanks without a number
	protected float FuelLitres(string f, int from, out bool ok)
	{
		if (!m_aFuelNodes)
		{
			m_aFuelNodes = {};
			m_FuelManager = SCR_FuelManagerComponent.Cast(m_Owner.FindComponent(SCR_FuelManagerComponent));
			if (m_FuelManager)
				m_FuelManager.GetFuelNodesList(m_aFuelNodes);
		}
		ok = m_FuelManager != null;
		if (!ok)
			return 0;
		if (f.Length() == from)
			return m_FuelManager.GetTotalFuel();
		int tank = f.Substring(from, f.Length() - from).ToInt() - 1;
		ok = m_aFuelNodes.IsIndexValid(tank) && m_aFuelNodes[tank];
		if (!ok)
			return 0;
		return m_aFuelNodes[tank].GetFuel();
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

	protected ADM_FixedWingSimulation m_Sim;

	//! Through the air, not over the ground: what the airspeed shows
	protected vector AirVelocity(vector velocity)
	{
		if (!m_Sim)
			m_Sim = ADM_FixedWingSimulation.Cast(m_Owner.FindComponent(ADM_FixedWingSimulation));
		if (!m_Sim)
			return velocity;
		return velocity + m_Sim.GetWindVector();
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
			return AirVelocity(vel).Length() * 1.943844;
		if (f == "GS")
			return Vector(vel[0], 0, vel[2]).Length() * 1.943844;
		if (f == "G")
			return m_fG;
		if (f == "ALT")
			return m_Owner.GetOrigin()[1] * 3.28084;
		if (f == "RALT")
		{
			// the terrain awareness system's down ray: height above trees and buildings too
			if (HasSignal("RadarAltitude"))
			{
				float ra = SignalValue("RadarAltitude");
				if (ra >= 0)
					return ra * 3.28084;
			}
			vector o = m_Owner.GetOrigin();
			return (o[1] - m_Owner.GetWorld().GetSurfaceY(o[0], o[2])) * 3.28084;
		}
		if (f == "VS")
			return vel[1] * 196.8504;
		if (f == "KMH")
			return AirVelocity(vel).Length() * 3.6;
		if (f == "ALTM")
			return m_Owner.GetOrigin()[1];
		if (f == "RALTM")
		{
			bool okRa;
			return FieldValue("RALT", okRa) / 3.28084;
		}
		if (f == "VSMS")
			return vel[1];
		if (f == "ACC")
			return m_fAcc;
		if (f.StartsWith("AIMRNG"))
		{
			ok = m_fAimRange >= 0;
			if (f == "AIMRNG_KM")
				return m_fAimRange / 1000;
			if (f == "AIMRNG_HM")
				return m_fAimRange / 100;
			return m_fAimRange;
		}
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
		if (f == "TRIMPITCH")
			return -Trim(ADM_InputType.Elevator);	// inside, forward (nose down) is positive like the stick
		if (f == "TRIMROLL")
			return Trim(ADM_InputType.Aileron);
		if (f == "TRIMYAW")
			return Trim(ADM_InputType.Rudder);
		if (f.StartsWith("FUELKG"))
			return FuelLitres(f, 6, ok) * KG_PER_LITRE;
		if (f.StartsWith("FUEL"))
			return FuelLitres(f, 4, ok) * KG_PER_LITRE * 2.20462;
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

	//! Value of a vehicle signal by name, 0 while it does not exist. Found signals are remembered by name, so the
	//! name lookup runs once per signal (missing ones are looked up again, as they may be created later)
	float SignalValue(string name)
	{
		if (!m_Signals)
			return 0;
		int i;
		if (!m_mSignalIndex.Find(name, i))
		{
			i = m_Signals.FindSignal(name);
			if (i == -1)
				return 0;
			m_mSignalIndex.Insert(name, i);
		}
		return m_Signals.GetSignalValue(i);
	}
	protected ref map<string, int> m_mSignalIndex = new map<string, int>();

	//! True when the vehicle has this signal now
	bool HasSignal(string name)
	{
		if (!m_Signals)
			return false;
		if (m_mSignalIndex.Contains(name))
			return true;
		int i = m_Signals.FindSignal(name);
		if (i == -1)
			return false;
		m_mSignalIndex.Insert(name, i);
		return true;
	}
}

//------------------------------------------------------------------------------------------------
//! A display text split into its literal parts and its {fields} once (see R3D_AircraftFlightData), so filling it
//! with live values does no parsing: R3D_AircraftFlightData.FillParsed. A leading "!" marks a blinking line.
class R3D_FlightText
{
	ref array<string> m_aLiteral = {};	//!< text before each field
	ref array<string> m_aField = {};	//!< field names, without decimals or tape spec
	ref array<int> m_aDecimals = {};	//!< -1: the field's default
	ref array<float> m_aStep = {};		//!< tape step, 0 when the field is not a tape label
	ref array<float> m_aAdd = {};		//!< tape offset
	string m_sTail;						//!< text after the last field
	bool m_bBlink;						//!< the text started with "!"

	//------------------------------------------------------------------------------------------------
	static R3D_FlightText Parse(string text)
	{
		R3D_FlightText t = new R3D_FlightText();
		if (text.StartsWith("!"))
		{
			t.m_bBlink = true;
			text = text.Substring(1, text.Length() - 1);
		}
		int open = text.IndexOf("{");
		while (open != -1)
		{
			int close = text.IndexOfFrom(open, "}");
			if (close == -1)
				break;
			string field = text.Substring(open + 1, close - open - 1);
			int decimals = -1;
			int colon = field.IndexOf(":");
			if (colon != -1)
			{
				decimals = field.Substring(colon + 1, field.Length() - colon - 1).ToInt();
				field = field.Substring(0, colon);
			}
			float step, add;
			int at = field.IndexOf("@");
			if (at != -1)
				field = SplitTape(field, at, step, add);
			t.m_aLiteral.Insert(text.Substring(0, open));
			t.m_aField.Insert(field);
			t.m_aDecimals.Insert(decimals);
			t.m_aStep.Insert(step);
			t.m_aAdd.Insert(add);
			text = text.Substring(close + 1, text.Length() - close - 1);
			open = text.IndexOf("{");
		}
		t.m_sTail = text;
		return t;
	}

	//! Splits a tape field "IAS@10+20" at its "@" (index at) into the field name, step (at least 0.001) and offset
	static string SplitTape(string f, int at, out float step, out float add)
	{
		string spec = f.Substring(at + 1, f.Length() - at - 1);
		add = 0;
		int sign = spec.IndexOf("+");
		if (sign == -1)
			sign = spec.IndexOf("-");
		if (sign != -1)
		{
			add = spec.Substring(sign, spec.Length() - sign).ToFloat();
			spec = spec.Substring(0, sign);
		}
		step = Math.Max(spec.ToFloat(), 0.001);
		return f.Substring(0, at);
	}
}
