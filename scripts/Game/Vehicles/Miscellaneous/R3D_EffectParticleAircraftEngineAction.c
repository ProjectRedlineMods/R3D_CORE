//------------------------------------------------------------------------------------------------
//! Effect module action for SCR_BaseEffectManagerComponent on ADM aircraft: plays the module's particle while one
//! ADM_EngineComponent turns (RPM above a fraction of its idle RPM) and stops it when the engine winds down.
//! Use one module per engine exhaust, each with this action and the engine's m_EngIndex.
//! A damage range picks which module plays: e.g. the clean exhaust below 0.5 damage and a second module with thick
//! smoke (m_bWhileStopped, so a failed engine keeps smoking) from 0.5 up.
[BaseContainerProps()]
class R3D_EffectParticleAircraftEngineAction : SCR_BaseEffectParticleAction
{
	[Attribute("1", desc: "m_EngIndex of the ADM_EngineComponent this exhaust belongs to")]
	protected int m_iEngineIndex;

	[Attribute("0.5", UIWidgets.Slider, desc: "The effect plays while the engine RPM is above this fraction of its idle (min) RPM", params: "0 1 0.05")]
	protected float m_fOnFraction;

	[Attribute("0", UIWidgets.Slider, desc: "Plays only with engine damage (ADM_EngineComponent.GetDamage) at or above this", params: "0 1 0.05")]
	protected float m_fMinDamage;

	[Attribute("1.01", UIWidgets.Slider, desc: "Plays only with engine damage below this", params: "0 1.01 0.05")]
	protected float m_fMaxDamage;

	[Attribute("0", desc: "Keep playing after the engine stops (smoke from a damaged or failed engine)")]
	protected bool m_bWhileStopped;

	protected ADM_EngineComponent m_Engine;
	protected bool m_bOn;

	//------------------------------------------------------------------------------------------------
	override void Init(notnull SCR_EffectModule module)
	{
		super.Init(module);
		IEntity owner = module.GetOwner();
		if (!owner)
			return;

		array<Managed> engines = {};
		owner.FindComponents(ADM_EngineComponent, engines);
		foreach (Managed m : engines)
		{
			ADM_EngineComponent engine = ADM_EngineComponent.Cast(m);
			if (engine && engine.GetIndex() == m_iEngineIndex)
			{
				m_Engine = engine;
				break;
			}
		}

		if (!m_Engine)
			Print(string.Format("R3D_EffectParticleAircraftEngineAction: no ADM_EngineComponent with index %1 on %2", m_iEngineIndex, owner), LogLevel.WARNING);
	}

	//------------------------------------------------------------------------------------------------
	override void DeInit()
	{
		if (m_bOn && m_Module)
			m_Module.TurnOff();

		m_bOn = false;
		m_Engine = null;
		super.DeInit();
	}

	//------------------------------------------------------------------------------------------------
	//! True while this module's particle plays
	bool IsPlaying()
	{
		return m_bOn;
	}

	//------------------------------------------------------------------------------------------------
	override void Update()
	{
		if (!m_Engine)
			return;

		float idle = m_Engine.GetMinRPM();
		bool turning = idle > 0 && m_Engine.GetRPM() >= idle * m_fOnFraction;
		float damage = m_Engine.GetDamage();
		bool on = damage >= m_fMinDamage && damage < m_fMaxDamage && (turning || (m_bWhileStopped && damage > 0));
		if (on == m_bOn)
			return;

		m_bOn = on;
		if (on)
			m_Module.TurnOn();
		else
			m_Module.TurnOff();
	}
}
