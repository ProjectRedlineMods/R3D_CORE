//! One place on the aircraft where vapour forms
[BaseContainerProps(), BaseContainerCustomStringTitleField("m_sEffect")]
class R3D_CondensationSource
{
	[Attribute("", UIWidgets.ResourceNamePicker, "Effect. Its axes: +X along the wing, +Y backward along the airflow, +Z up", "ptc")]
	ResourceName m_sEffect;

	[Attribute("0 0 0", UIWidgets.Coords, "Where it sits, model space")]
	vector m_vPosition;

	[Attribute("0", UIWidgets.EditBox, "Tilt to the wing's dihedral, degrees: positive lifts the +x side")]
	float m_fRoll;

	[Attribute("0", UIWidgets.EditBox, "Lift pressure at which vapour starts in fully damp air, kPa")]
	float m_fStart;

	[Attribute("0", UIWidgets.EditBox, "Lift pressure of the strongest vapour in fully damp air, kPa")]
	float m_fFull;

	ParticleEffectEntity m_Effect;
	float m_fShown;		// strength last given to the effect
	float m_fLevel;		// smoothed strength, 0..1
}

[ComponentEditorProps(category: "R3D/Aircraft", description: "Vapour over the wings and off the wingtips in hard turns, more of it in damp air")]
class R3D_CondensationComponentClass : R3D_AircraftFrameComponentClass
{
}

//! Arma Reforger (Enfusion) R3D Core: condensation. Vapour forms where the wing lifts hard: each source follows the lift
//! pressure of its side of the main wing (ADM_FixedWingSimulation.GetWingLiftPressure) between its own start and full
//! values. Drier air raises both. Not the g load: that is only known where the full flight model runs.
//!
//! Every player's machine works it out from its own copy of the flight and nothing is sent. A dedicated server does
//! nothing. An aircraft that does not pull costs a few comparisons a frame and has no effect entities.
class R3D_CondensationComponent : R3D_AircraftFrameComponent
{
	[Attribute("", UIWidgets.Object, "Where vapour forms", category: "Condensation")]
	protected ref array<ref R3D_CondensationSource> m_aSources;

	[Attribute("2", UIWidgets.EditBox, "In the driest air the start and full values are this many times higher", category: "Condensation")]
	protected float m_fDryFactor;

	[Attribute("0.35", UIWidgets.Slider, "Dampness of the air on a clear day (rain, fog and cloud raise it to 1)", "0 1 0.05", category: "Condensation")]
	protected float m_fClearDampness;

	[Attribute("2500", UIWidgets.EditBox, "Shown while the camera is nearer than this, metres", category: "Condensation")]
	protected float m_fRange;

	static const float RISE = 0.08;			// s, how fast vapour builds
	static const float FALL = 0.2;			// s, how fast it goes
	static const float ON = 0.08;			// strength at which an effect starts
	static const float OFF = 0.03;			// and at which it stops
	static const float STEP = 0.04;			// smallest change handed to the particles
	static const float LOOK_EVERY = 1;		// s between checks of the distance
	static const float WEATHER_EVERY = 5;	// s between looks at the weather

	protected ADM_FixedWingSimulation m_Sim;
	protected float m_fDamp = -1;
	protected float m_fNextLook;
	protected float m_fNextWeather;
	protected bool m_bNear;
	protected bool m_bShowing;
	protected bool m_bOff;
	protected static float s_fTestDamp = -2;	// -r3dDamp <0..1>: fixed dampness for tests; -1 none, -2 not read yet

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		if (System.IsConsoleApp() || !GetGame().InPlayMode() || !m_aSources || m_aSources.IsEmpty())
			return;
		m_Sim = ADM_FixedWingSimulation.Cast(owner.FindComponent(ADM_FixedWingSimulation));
		if (!m_Sim)
			return;
		if (s_fTestDamp < -1)
		{
			s_fTestDamp = -1;
			string damp;
			if (System.GetCLIParam("r3dDamp", damp))
				s_fTestDamp = Math.Clamp(damp.ToFloat(), 0, 1);
		}
		SetEventMask(owner, EntityEvent.FRAME);
	}

	override void OnDelete(IEntity owner)
	{
		StopAll();
		super.OnDelete(owner);
	}

	//------------------------------------------------------------------------------------------------
	//! Strength of a source now, 0..1. For tests
	float GetLevel(int source)
	{
		if (!m_aSources || !m_aSources.IsIndexValid(source))
			return 0;
		return m_aSources[source].m_fLevel;
	}

	float GetDampness()
	{
		return m_fDamp;
	}

	//! Off: no vapour, whatever the flight does
	void SetShown(bool shown)
	{
		m_bOff = !shown;
		if (m_bOff)
			StopAll();
	}

	int GetSourceCount()
	{
		if (!m_aSources)
			return 0;
		return m_aSources.Count();
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		super.EOnFrame(owner, timeSlice);
		if (m_bOff)
			return;
		float now = owner.GetWorld().GetWorldTime() / 1000.0;
		if (now >= m_fNextLook || m_fNextLook > now + LOOK_EVERY)
		{
			m_fNextLook = now + LOOK_EVERY;
			vector cam[4];
			owner.GetWorld().GetCurrentCamera(cam);
			Physics ph = owner.GetPhysics();
			m_bNear = ph && ph.IsActive() && vector.DistanceSq(cam[3], owner.GetOrigin()) < m_fRange * m_fRange;
		}
		if (!m_bNear)
		{
			if (m_bShowing)
				StopAll();
			return;
		}
		if (m_fDamp < 0 || now >= m_fNextWeather || m_fNextWeather > now + WEATHER_EVERY)
		{
			m_fNextWeather = now + WEATHER_EVERY;
			m_fDamp = LookAtWeather(owner);
		}
		float dry = 1000 * (1 + (m_fDryFactor - 1) * (1 - m_fDamp));	// kPa to Pa, higher in dry air
		m_bShowing = false;
		foreach (R3D_CondensationSource s : m_aSources)
		{
			float goal = 0;
			int side = s.m_vPosition[0] > 0;
			if (s.m_fFull > s.m_fStart)
				goal = Math.Clamp((m_Sim.GetWingLiftPressure(side) / dry - s.m_fStart) / (s.m_fFull - s.m_fStart), 0, 1);
			float tau = FALL;
			if (goal > s.m_fLevel)
				tau = RISE;
			s.m_fLevel += (goal - s.m_fLevel) * timeSlice / (timeSlice + tau);
			Show(owner, s);
			if (s.m_Effect)
				m_bShowing = true;
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void Show(IEntity owner, R3D_CondensationSource s)
	{
		if (!s.m_Effect)
		{
			if (s.m_fLevel < ON || s.m_sEffect.IsEmpty())
				return;
			ParticleEffectEntitySpawnParams params = new ParticleEffectEntitySpawnParams();
			float roll = s.m_fRoll * Math.DEG2RAD;
			// the effect's own axes: along the wing, backward, up
			params.Transform[0] = Vector(Math.Cos(roll), Math.Sin(roll), 0);
			params.Transform[1] = "0 0 -1";
			params.Transform[2] = Vector(-Math.Sin(roll), Math.Cos(roll), 0);
			params.Transform[3] = s.m_vPosition;
			params.Parent = owner;
			params.PlayOnSpawn = true;
			params.UseFrameEvent = true;
			params.DeleteWhenStopped = true;
			s.m_Effect = ParticleEffectEntity.SpawnParticleEffect(s.m_sEffect, params);
			s.m_fShown = -1;
			if (!s.m_Effect)
				return;
		}
		else if (s.m_fLevel < OFF)
		{
			Stop(s);
			return;
		}
		if (Math.AbsFloat(s.m_fLevel - s.m_fShown) < STEP)
			return;
		Particles particles = s.m_Effect.GetParticles();
		if (!particles)
			return;
		s.m_fShown = s.m_fLevel;
		// -1: every emitter
		particles.MultParam(-1, EmitterParam.BIRTH_RATE, s.m_fLevel);
		particles.MultParam(-1, EmitterParam.SIZE, 0.6 + 0.4 * s.m_fLevel);
	}

	protected void Stop(R3D_CondensationSource s)
	{
		if (s.m_Effect)
			s.m_Effect.StopEmission();	// goes by itself once its last particles have
		s.m_Effect = null;
	}

	protected void StopAll()
	{
		m_bShowing = false;
		if (!m_aSources)
			return;
		foreach (R3D_CondensationSource s : m_aSources)
		{
			Stop(s);
			s.m_fLevel = 0;
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Arma Reforger has no humidity: worked out from rain, fog and cloud where the aircraft is, 0..1
	protected float LookAtWeather(IEntity owner)
	{
		if (s_fTestDamp >= 0)
			return s_fTestDamp;
		float wet = 0;	// overcast reads 0 clear, 1 cloudy, 2 overcast
		ChimeraWorld world = ChimeraWorld.CastFrom(owner.GetWorld());
		TimeAndWeatherManagerEntity weather;
		if (world)
			weather = world.GetTimeAndWeatherManager();
		LocalWeatherSituation here = new LocalWeatherSituation();
		if (weather && weather.TryGetCompleteLocalWeather(here, 0, owner.GetOrigin()))
			wet = Math.Max(Math.Max(here.GetRainIntensity() * 3, here.GetFog() * 2), here.GetOvercast() * 0.6);
		return m_fClearDampness + (1 - m_fClearDampness) * Math.Clamp(wet, 0, 1);
	}
}
