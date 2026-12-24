//! One needle, drum or other moving part of an instrument, driven by a value of the flight data
[BaseContainerProps(), SCR_BaseContainerCustomTitleField("m_sSignal")]
class R3D_NeedleBinding
{
	[Attribute("", UIWidgets.EditBox, "What it shows: a field of R3D_AircraftFlightData (IAS, ALT, VS, HDG, PITCH, ROLL, RPM1, LOAD1 ...), or signal:<name> for a signal of the aircraft")]
	string m_sSource;

	[Attribute("", UIWidgets.EditBox, "Signal it sets: the animation graph variable (or material parameter) of the needle")]
	string m_sSignal;

	[Attribute("1", UIWidgets.EditBox, "The value times this ... (knots to km/h 1.852, feet to metres 0.3048, feet a minute to m/s 0.00508)")]
	float m_fScale;

	[Attribute("0", UIWidgets.EditBox, "... plus this")]
	float m_fOffset;

	[Attribute("0", UIWidgets.EditBox, "Lowest value the dial shows")]
	float m_fMin;

	[Attribute("0", UIWidgets.EditBox, "Highest value the dial shows (both 0: no limits)")]
	float m_fMax;

	[Attribute("0", UIWidgets.EditBox, "How fast it follows, share of the way per second (0: at once)")]
	float m_fRate;

	[Attribute("0", UIWidgets.CheckBox, "Only with electrical power; without, it goes to the value below")]
	bool m_bNeedsPower;

	[Attribute("0", UIWidgets.EditBox, "Shown without power")]
	float m_fUnpowered;

	string m_sFrom;			// signal:<name>: that name
	int m_iFrom = -1;		// its signal once found
}

[ComponentEditorProps(category: "R3D/Aircraft", description: "Drives the needles of the cockpit instruments")]
class R3D_InstrumentSignalsComponentClass : R3D_AircraftFrameComponentClass
{
}

//------------------------------------------------------------------------------------------------
//! Feeds an aircraft's modelled instruments (Arma Reforger): sets local signals from the aircraft's flight data, which its
//! animation graph turns into needle angles. Simple dials are a list in the prefab (m_aNeedles); an aircraft with readings
//! of its own derives from this class and overrides UpdateNeedles (call super for the list).
//! Worked out on every machine that shows the aircraft, remote proxies too, from replicated state and only while a camera
//! is near: nothing is replicated, and a dedicated server skips it.
class R3D_InstrumentSignalsComponent : R3D_AircraftFrameComponent
{
	[Attribute("60", UIWidgets.EditBox, "Instruments update while a camera is within this distance, m")]
	protected float m_fRange;

	[Attribute("4", UIWidgets.EditBox, "How fast needles set with SetSmooth follow their value (share per second)")]
	protected float m_fNeedleRate;

	[Attribute(desc: "Needles that show a value of the flight data")]
	protected ref array<ref R3D_NeedleBinding> m_aNeedles;

	protected ref R3D_AircraftFlightData m_Data;
	protected bool m_bAway;
	protected SignalsManagerComponent m_Signals;
	protected ADM_AirplaneControllerComponent m_Controller;
	protected FuelManagerComponent m_Fuel;
	protected ref map<string, int> m_mIdx = new map<string, int>();
	protected ref map<string, float> m_mSmooth = new map<string, float>();

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		if (System.IsConsoleApp())
			return;	// a dedicated server shows no cockpit
		SetEventMask(owner, EntityEvent.FRAME);
	}

	//! Once, when a camera first comes near: look up what UpdateNeedles needs. False: try again next frame.
	protected bool Prepare(IEntity owner)
	{
		m_Signals = SignalsManagerComponent.Cast(owner.FindComponent(SignalsManagerComponent));
		if (!m_Signals)
			return false;
		m_Fuel = FuelManagerComponent.Cast(owner.FindComponent(FuelManagerComponent));
		m_Controller = ADM_AirplaneControllerComponent.Cast(owner.FindComponent(ADM_AirplaneControllerComponent));
		return true;
	}

	//! No camera near: the needles stand still
	protected void OnAway()
	{
	}

	//------------------------------------------------------------------------------------------------
	protected bool CameraNear(IEntity owner)
	{
		CameraManager cams = GetGame().GetCameraManager();
		if (!cams || !cams.CurrentCamera())
			return false;
		return vector.DistanceSq(cams.CurrentCamera().GetOrigin(), owner.GetOrigin()) < m_fRange * m_fRange;
	}

	//! Engine with this index (m_EngIndex, from 1), or null
	protected ADM_EngineComponent FindEngine(int index)
	{
		if (!m_Controller)
			return null;
		foreach (ADM_EngineComponent engine : m_Controller.GetEngines())
		{
			if (engine.GetIndex() == index)
				return engine;
		}
		return null;
	}

	protected void Set(string name, float value)
	{
		int idx;
		if (!m_mIdx.Find(name, idx))
		{
			idx = m_Signals.AddOrFindSignal(name, value);
			m_mIdx.Insert(name, idx);
		}
		m_Signals.SetSignalValue(idx, value);
	}

	//! A value that swings to its target instead of jumping
	protected void SetSmooth(string name, float target, float timeSlice)
	{
		Swing(name, target, timeSlice * m_fNeedleRate);
	}

	protected void Swing(string name, float target, float share)
	{
		float v;
		if (!m_mSmooth.Find(name, v))
			v = target;
		v += (target - v) * Math.Clamp(share, 0, 1);
		m_mSmooth.Set(name, v);
		Set(name, v);
	}

	//! Exponential approach of a reading towards its value with time constant tau, seconds
	protected static float Lag(float reading, float value, float dt, float tau)
	{
		if (tau <= 0)
			return value;
		return reading + (value - reading) * dt / (tau + dt);
	}

	//------------------------------------------------------------------------------------------------
	//! The needles, each frame a camera is near. m_Data is up to date.
	protected void UpdateNeedles(IEntity owner, float timeSlice)
	{
		if (!m_aNeedles)
			return;
		bool power = m_Data.HasPower();
		foreach (R3D_NeedleBinding needle : m_aNeedles)
		{
			float value = needle.m_fUnpowered;
			if (power || !needle.m_bNeedsPower)
			{
				bool ok = true;
				if (!needle.m_sFrom.IsEmpty())
				{
					if (needle.m_iFrom == -1)
						needle.m_iFrom = m_Signals.FindSignal(needle.m_sFrom);
					ok = needle.m_iFrom != -1;
					if (ok)
						value = m_Signals.GetSignalValue(needle.m_iFrom);
				}
				else
					value = m_Data.FieldValue(needle.m_sSource, ok);
				if (!ok)
					continue;
				value = value * needle.m_fScale + needle.m_fOffset;
				if (needle.m_fMin < needle.m_fMax)
					value = Math.Clamp(value, needle.m_fMin, needle.m_fMax);
			}
			if (needle.m_fRate > 0)
				Swing(needle.m_sSignal, value, timeSlice * needle.m_fRate);
			else
				Set(needle.m_sSignal, value);
		}
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		if (timeSlice <= 0 || !CameraNear(owner))
		{
			m_bAway = true;
			OnAway();
			return;
		}
		if (!m_Data)
		{
			if (!Prepare(owner))
				return;
			m_Data = new R3D_AircraftFlightData(owner);
			if (m_aNeedles)
			{
				foreach (R3D_NeedleBinding needle : m_aNeedles)
				{
					if (needle.m_sSource.StartsWith("signal:"))
						needle.m_sFrom = needle.m_sSource.Substring(7, needle.m_sSource.Length() - 7);
				}
			}
		}
		if (m_bAway)
			m_Data.ResetHistory();	// G and ACC are worked out from one frame to the next
		m_bAway = false;
		m_Data.Update(timeSlice);
		UpdateNeedles(owner, timeSlice);
	}
}
