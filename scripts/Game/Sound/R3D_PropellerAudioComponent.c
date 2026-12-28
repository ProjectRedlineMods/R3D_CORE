//! One propeller whose sound follows one engine. An aircraft with more to set for each derives from it.
[BaseContainerProps()]
class R3D_PropSoundEntry
{
	[Attribute("1", UIWidgets.EditBox, "Engine index (ADM_EngineComponent m_EngIndex) that turns this propeller")]
	int m_iEngineIndex;

	[Attribute("", UIWidgets.EditBox, "SlotManagerComponent slot holding the propeller. Its entity needs a SignalsManagerComponent and a SoundComponent with the propeller's sound project.")]
	string m_sPropSlot;

	ADM_EngineComponent m_Engine;
	IEntity m_Prop;
	SignalsManagerComponent m_Signals;
	int m_iPropRPM = -1;
	int m_iEngineOn = -1;
	int m_iLoad = -1;
	int m_iLoadGraph = -1;
	int m_iUnderControl = -1;
	int m_iSpeed = -1;
	float m_fRevBlend;	// 0 forward .. 1 reverse, as heard
	float m_fLoad;	// blade load as heard, eased toward the engine's load
}

[ComponentEditorProps(category: "R3D/Aircraft", description: "Drives the propeller sound signals for turboprop aircraft")]
class R3D_PropellerAudioComponentClass : R3D_AircraftFrameComponentClass
{
}

//! Turboprops keep turning at ground idle, but the shared R3D "RPM" signal is the thrust input (0 at idle),
//! which would leave the propeller sound silent. This drives the propeller sound from the engines instead (Arma Reforger).
//!
//! Each propeller plays its own loop (a sound project on the propeller entity), so it is heard from its own engine,
//! starts with its own engine and is as loud as the number of turning propellers. Signals set on each propeller:
//! - PropRPM: from just over 0.15 (where the loop starts) at the first turn, up to m_fIdleLevel at idle RPM. Once running
//!   it is nearly constant (constant-speed propellers): the tone then follows the blade load, by m_fLoadTone at full load.
//! - AircraftIsEngineOn: 1 while the propeller turns, so the loop winds down with it after shutdown.
//! - PropLoad: blade load 0..1 (ADM_EngineComponent.GetPropLoad), eased over m_fLoadFadeTime; climbRate: the same times
//!   m_fLoadToGraph, for sound graphs built for helicopters.
//! - UnderPlayerControl and Speed: copied from the aircraft (cabin attenuation, airspeed load).
//! The aircraft also gets PropRPM averaged over its engines.
//!
//! For more (reverse, start and stop recordings, engines that differ) derive from this class and override BindProp and
//! UpdateProp, or BeforeProps and AfterProps for the aircraft as a whole.
//! Runs on every machine from replicated engine state, so it needs no networking of its own.
class R3D_PropellerAudioComponent : R3D_AircraftFrameComponent
{
	//! The sound graphs start the propeller loop when PropRPM > 0.15
	static const float START_LEVEL = 0.151;
	static const float QUIET_AFTER = 6;		// s with nothing to hear until it stops working it out

	[Attribute("0.99", UIWidgets.Slider, "PropRPM at ground idle (engine at MinRPM), where the idle loop plays at its own pitch", "0.2 1.4 0.01")]
	protected float m_fIdleLevel;

	[Attribute("-0.05", UIWidgets.Slider, "PropRPM change at full blade load: the tone shift as the blades take a bigger bite (negative = deeper)", "-0.3 0.3 0.01")]
	protected float m_fLoadTone;

	[Attribute("0", UIWidgets.Slider, "Extra seconds for the sound to go from idle to full load (and back). 0 keeps the sound in step with thrust and RPM: the engine already spools its power over m_fThrottleResponseTime and the blades turn with it.", "0 15 0.5")]
	protected float m_fLoadFadeTime;

	[Attribute("15", UIWidgets.Slider, "Sound graph load input (climbRate) at full blade load", "0 20 0.5")]
	protected float m_fLoadToGraph;

	[Attribute("0", UIWidgets.Slider, "How much the aircraft muffles the sounds from outside (other aircraft, weapons, blasts) for the players in it: 0 not at all, 1 fully", "0 1 0.05")]
	protected float m_fOutsideMuffle;

	[Attribute(desc: "Propellers with their own sound")]
	protected ref array<ref R3D_PropSoundEntry> m_aProps;

	protected SignalsManagerComponent m_Signals;
	protected SlotManagerComponent m_Slots;
	protected ref array<ADM_EngineComponent> m_aEngines = {};
	protected int m_iPropRPM = -1;
	protected int m_iUnderControl = -1;
	protected int m_iSpeed = -1;
	protected float m_fRefreshTimer;
	protected float m_fQuietFor;

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		if (System.IsConsoleApp())
			return;
		if (!m_aProps)
			m_aProps = {};

		m_Signals = SignalsManagerComponent.Cast(owner.FindComponent(SignalsManagerComponent));
		m_Slots = SlotManagerComponent.Cast(owner.FindComponent(SlotManagerComponent));
		if (!m_Signals)
			return;

		array<Managed> found = {};
		owner.FindComponents(ADM_EngineComponent, found);
		foreach (Managed m : found)
		{
			ADM_EngineComponent engine = ADM_EngineComponent.Cast(m);
			if (engine && engine.GetMaxRPM() > 0)
				m_aEngines.Insert(engine);
		}
		if (m_aEngines.IsEmpty())
			return;

		if (m_aProps)
		{
			foreach (R3D_PropSoundEntry entry : m_aProps)
			{
				foreach (ADM_EngineComponent engine2 : m_aEngines)
				{
					if (engine2.GetIndex() == entry.m_iEngineIndex)
						entry.m_Engine = engine2;
				}
			}
		}

		m_iPropRPM = m_Signals.AddOrFindSignal("PropRPM");
		m_iUnderControl = m_Signals.FindSignal("UnderPlayerControl");
		m_iSpeed = m_Signals.FindSignal("Speed");
		BindAircraft(owner);
		SetEventMask(owner, EntityEvent.FRAME);
	}

	//! Find or add further signals of the aircraft here (m_Signals)
	protected void BindAircraft(IEntity owner)
	{
	}

	//! Find or add further signals of a propeller here (entry.m_Signals)
	protected void BindProp(R3D_PropSoundEntry entry)
	{
	}

	//! Once a frame, before the propellers
	protected void BeforeProps(IEntity owner, float timeSlice)
	{
	}

	//! Once a frame, after the propellers
	protected void AfterProps(IEntity owner, float timeSlice)
	{
	}

	//! Nothing to hear and nothing left to fade
	protected bool IsQuiet()
	{
		foreach (ADM_EngineComponent engine : m_aEngines)
		{
			if (engine.GetEngineStatus() || engine.GetRPM() > 0)
				return false;
		}
		if (m_fLoadFadeTime <= 0)
			return true;
		foreach (R3D_PropSoundEntry entry : m_aProps)
		{
			if (entry.m_Engine && entry.m_Signals && Math.AbsFloat(entry.m_fLoad - entry.m_Engine.GetPropLoad()) > 0.01)
				return false;
		}
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! PropRPM of one engine: 0 when stopped, just above the sound graph's start threshold as soon as the propeller
	//! turns, m_fIdleLevel at idle RPM
	protected float Level(ADM_EngineComponent engine)
	{
		float idle = engine.GetMinRPM();
		float rpm = engine.GetRPM();
		if (idle <= 0 || rpm <= 0)
			return 0;
		return START_LEVEL + (m_fIdleLevel - START_LEVEL) * rpm / idle;
	}

	//! Share of its idle RPM this engine turns at, 0..1
	protected float Spin(ADM_EngineComponent engine)
	{
		if (engine.GetMinRPM() <= 0)
			return 0;
		return Math.Clamp(engine.GetRPM() / engine.GetMinRPM(), 0, 1);
	}

	//! The blade load as heard, eased toward the engine's
	protected float EaseLoad(R3D_PropSoundEntry entry, float timeSlice)
	{
		float target = entry.m_Engine.GetPropLoad();
		if (m_fLoadFadeTime <= 0)
			entry.m_fLoad = target;
		else if (entry.m_fLoad < target)
			entry.m_fLoad = Math.Min(entry.m_fLoad + timeSlice / m_fLoadFadeTime, target);
		else
			entry.m_fLoad = Math.Max(entry.m_fLoad - timeSlice / m_fLoadFadeTime, target);
		return entry.m_fLoad;
	}

	//! Moves how much of reverse is heard toward target over these seconds, and returns it eased in and out
	protected float EaseReverse(R3D_PropSoundEntry entry, float target, float inTime, float outTime, float timeSlice)
	{
		if (entry.m_fRevBlend < target)
			entry.m_fRevBlend = Math.Min(entry.m_fRevBlend + timeSlice / Math.Max(inTime, 0.001), target);
		else
			entry.m_fRevBlend = Math.Max(entry.m_fRevBlend - timeSlice / Math.Max(outTime, 0.001), target);
		return entry.m_fRevBlend * entry.m_fRevBlend * (3 - 2 * entry.m_fRevBlend);
	}

	//------------------------------------------------------------------------------------------------
	//! One propeller, each frame
	protected void UpdateProp(IEntity owner, R3D_PropSoundEntry entry, ADM_EngineComponent engine, float timeSlice)
	{
		float load = EaseLoad(entry, timeSlice);
		float level = Level(engine);
		if (level > 0)
			level = Math.Max(level + m_fLoadTone * load, START_LEVEL);
		SetProp(entry, level, engine.GetRPM() > 0, load, load * m_fLoadToGraph);
	}

	protected void SetProp(R3D_PropSoundEntry entry, float level, bool turning, float load, float graphLoad)
	{
		float on = 0;
		if (turning)
			on = 1;
		entry.m_Signals.SetSignalValue(entry.m_iPropRPM, level);
		entry.m_Signals.SetSignalValue(entry.m_iEngineOn, on);
		entry.m_Signals.SetSignalValue(entry.m_iLoad, load);
		entry.m_Signals.SetSignalValue(entry.m_iLoadGraph, graphLoad);
	}

	//------------------------------------------------------------------------------------------------
	//! Finds the propeller entities (slots fill in after init and can be replaced), then their signals
	protected void Resolve()
	{
		if (!m_Slots || !m_aProps)
			return;

		foreach (R3D_PropSoundEntry entry : m_aProps)
		{
			IEntity prop;
			EntitySlotInfo slot = m_Slots.GetSlotByName(entry.m_sPropSlot);
			if (slot)
				prop = slot.GetAttachedEntity();
			if (prop == entry.m_Prop)
				continue;

			entry.m_Prop = prop;
			entry.m_Signals = null;
			if (!prop)
				continue;
			entry.m_Signals = SignalsManagerComponent.Cast(prop.FindComponent(SignalsManagerComponent));
			if (!entry.m_Signals)
				continue;

			entry.m_iPropRPM = entry.m_Signals.AddOrFindSignal("PropRPM");
			entry.m_iEngineOn = entry.m_Signals.AddOrFindSignal("AircraftIsEngineOn");
			entry.m_iLoad = entry.m_Signals.AddOrFindSignal("PropLoad");
			entry.m_iLoadGraph = entry.m_Signals.AddOrFindSignal("climbRate");
			entry.m_iUnderControl = entry.m_Signals.AddOrFindSignal("UnderPlayerControl");
			entry.m_iSpeed = entry.m_Signals.AddOrFindSignal("Speed");
			BindProp(entry);
		}
	}

	//------------------------------------------------------------------------------------------------
	override void OnDelete(IEntity owner)
	{
		R3D_OutsideMuffle.Listen(owner, false, 0);
		super.OnDelete(owner);
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		// also with the engines off: the others outside may run
		if (m_fOutsideMuffle > 0)
			R3D_OutsideMuffle.Listen(owner, R3D_OutsideMuffle.IsLocalPlayerInside(owner), m_fOutsideMuffle);

		if (!IsQuiet())
			m_fQuietFor = 0;
		else if (m_fQuietFor > QUIET_AFTER)
			return;
		else
			m_fQuietFor += timeSlice;

		float sum;
		foreach (ADM_EngineComponent engine : m_aEngines)
			sum += Level(engine);
		m_Signals.SetSignalValue(m_iPropRPM, sum / m_aEngines.Count());

		m_fRefreshTimer -= timeSlice;
		if (m_fRefreshTimer <= 0)
		{
			m_fRefreshTimer = 2;
			Resolve();
		}
		BeforeProps(owner, timeSlice);

		float underControl, speed;
		if (m_iUnderControl != -1)
			underControl = m_Signals.GetSignalValue(m_iUnderControl);
		if (m_iSpeed != -1)
			speed = m_Signals.GetSignalValue(m_iSpeed);
		foreach (R3D_PropSoundEntry entry : m_aProps)
		{
			if (!entry.m_Signals || !entry.m_Engine)
				continue;
			UpdateProp(owner, entry, entry.m_Engine, timeSlice);
			entry.m_Signals.SetSignalValue(entry.m_iUnderControl, underControl);
			entry.m_Signals.SetSignalValue(entry.m_iSpeed, speed);
		}
		AfterProps(owner, timeSlice);
	}
}
