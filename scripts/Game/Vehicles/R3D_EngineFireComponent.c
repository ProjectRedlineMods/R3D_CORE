//! One engine that can catch fire
[BaseContainerProps(), BaseContainerCustomStringTitleField("m_sHitZone")]
class R3D_EngineFireEntry
{
	[Attribute("1", UIWidgets.EditBox, "Number of the engine (ADM_EngineComponent)")]
	int m_iEngine;

	[Attribute("", UIWidgets.EditBox, "Hit zone of the engine")]
	string m_sHitZone;

	[Attribute("", UIWidgets.EditBox, "Vehicle signal of its fire handle: 1 when pulled")]
	string m_sHandle;

	[Attribute("0 0 0", UIWidgets.Coords, "Where the fire shows, model space")]
	vector m_vPlace;

	// server
	HitZone m_HitZone;
	float m_fDamage;		// at the last look, 0..1
	float m_fBurning;		// s it has burnt
	bool m_bSpread;			// has reached the aircraft
	float m_fOutIn = -1;	// s until it is out, -1: burns on
	// every machine that draws
	ParticleEffectEntity m_Fire;
}

[ComponentEditorProps(category: "R3D/Aircraft", description: "Engine fires, fire handles and extinguisher bottles")]
class R3D_EngineFireComponentClass : R3D_MFDTextComponentClass
{
}

//! Arma Reforger: an engine that takes enough damage can catch fire. The fire goes on damaging the engine and, left alone, spreads to
//! the aircraft. Pulling the engine's fire handle stops the engine and cuts its fuel: the fire then goes out slowly by itself.
//! With the handle pulled the crew can also discharge an extinguisher bottle, which puts it out at once most times.
//! An aircraft flown by AI alone does both by itself after a while. The server decides everything.
//! Text fields: {FIRE_n} "FIRE" while engine n burns, "OFF" with its handle pulled; {FIRE} "FIRE ENG 2" for the first burning
//! one; {BOTTLES} bottles left
class R3D_EngineFireComponent : R3D_MFDTextComponent
{
	[Attribute("", UIWidgets.Object, "Engines")]
	protected ref array<ref R3D_EngineFireEntry> m_aEngines;

	[Attribute("0.3", UIWidgets.Slider, "Damage of an engine from which it can catch fire", "0 1 0.05")]
	protected float m_fFireDamage;

	[Attribute("0.5", UIWidgets.Slider, "Chance of a fire each time such an engine is hit", "0 1 0.05")]
	protected float m_fChance;

	[Attribute("0.01", UIWidgets.EditBox, "Share of the engine's health a fire takes each second")]
	protected float m_fBurnRate;

	[Attribute("75", UIWidgets.EditBox, "Seconds until a fire spreads to the aircraft; 0: never")]
	protected float m_fSpreadTime;

	[Attribute("Hull", UIWidgets.EditBox, "Hit zone (SCR_FlammableHitZone) a fire spreads to")]
	protected string m_sSpreadTo;

	[Attribute("25", UIWidgets.EditBox, "Seconds a fire lasts once the handle has cut the fuel")]
	protected float m_fStarveTime;

	[Attribute("2", UIWidgets.EditBox, "Extinguisher bottles")]
	protected int m_iBottles;

	[Attribute("0.8", UIWidgets.Slider, "Chance that one bottle puts the fire out", "0 1 0.05")]
	protected float m_fBottleChance;

	[Attribute("8", UIWidgets.EditBox, "Seconds until an AI crew acts; 0: never")]
	protected float m_fAITime;

	[Attribute("{93CAB5E5559B5C32}Particles/Vehicle/Vehicle_fire_engine_big.ptc", UIWidgets.ResourceNamePicker, "Effect of a fire", "ptc")]
	protected ResourceName m_sFire;

	static const float STEP = 0.25;
	static const float HIT = 0.02;			// more damage than this between two looks counts as a hit
	static const float REFILL_TIME = 30;	// s parked with everything off until the ground crew has changed the bottles

	[RplProp(onRplName: "ShowFires")]
	protected int m_iFires;		// a bit for each entry
	[RplProp()]
	protected int m_iUsed;
	[RplProp(onRplName: "ShowTurns")]
	protected int m_iTurned;	// 2 bits for each entry: 0 not turned, 1 for the first bottle, 2 for the second

	protected float m_fParked;

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		if (!GetGame().InPlayMode() || !m_aEngines || !Replication.IsServer())
			return;
		FindZones();	// before the first hit; Step tries again for what is not there yet
		GetGame().GetCallqueue().CallLater(Step, STEP * 1000, true);
	}

	override void OnDelete(IEntity owner)
	{
		if (GetGame() && GetGame().GetCallqueue())
			GetGame().GetCallqueue().Remove(Step);
		if (m_aEngines)
		{
			foreach (R3D_EngineFireEntry e : m_aEngines)
			{
				if (e.m_Fire)
					SCR_EntityHelper.DeleteEntityAndChildren(e.m_Fire);
			}
		}
		super.OnDelete(owner);
	}

	//------------------------------------------------------------------------------------------------
	protected int IndexOf(int engine)
	{
		foreach (int i, R3D_EngineFireEntry e : m_aEngines)
		{
			if (e.m_iEngine == engine)
				return i;
		}
		return -1;
	}

	bool IsBurning(int engine)
	{
		int i = IndexOf(engine);
		return i != -1 && (m_iFires & (1 << i)) != 0;
	}

	//! Engines burning now
	int CountFires()
	{
		int count;
		for (int i = 0; m_aEngines && i < m_aEngines.Count(); i++)
		{
			if ((m_iFires & (1 << i)) != 0)
				count++;
		}
		return count;
	}

	bool IsHandlePulled(int engine)
	{
		int i = IndexOf(engine);
		ADM_AirplaneControllerComponent controller = R3D_CrewAccess.ControllerOf(GetOwner());
		return i != -1 && controller && controller.GetSetSignal(m_aEngines[i].m_sHandle, 0) > 0.5;
	}

	//! The fire handle of this engine holds its fuel off: it must not start. False on an aircraft without fire handles.
	static bool IsCutOff(IEntity aircraft, int engine)
	{
		if (!aircraft)
			return false;
		R3D_EngineFireComponent fire = R3D_EngineFireComponent.Cast(aircraft.GetRootParent().FindComponent(R3D_EngineFireComponent));
		return fire && fire.m_aEngines && fire.IsHandlePulled(engine);
	}

	int GetBottlesLeft()
	{
		return Math.Max(m_iBottles - m_iUsed, 0);
	}

	//------------------------------------------------------------------------------------------------
	//! Server: starts a fire (damage does it by itself)
	void Ignite(int engine)
	{
		int i = IndexOf(engine);
		if (i == -1 || !Replication.IsServer() || (m_iFires & (1 << i)) != 0)
			return;
		m_aEngines[i].m_fBurning = 0;
		m_aEngines[i].m_fOutIn = -1;
		m_aEngines[i].m_bSpread = false;
		SetFires(m_iFires | (1 << i));
	}

	protected void SetFires(int fires)
	{
		if (fires == m_iFires)
			return;
		m_iFires = fires;
		Replication.BumpMe();
		ShowFires();
	}

	//! Server: one bottle into this engine. Only with its handle pulled.
	bool Discharge(int engine)
	{
		if (!Replication.IsServer() || !IsHandlePulled(engine) || GetBottlesLeft() == 0)
			return false;
		m_iUsed++;
		int i = IndexOf(engine);
		int turn = 1;
		if (m_iUsed > 1)
			turn = 2;
		int shift = 2 * i;
		m_iTurned = (m_iTurned & ~(3 << shift)) | (turn << shift);
		Replication.BumpMe();
		ShowTurns();
		if (IsBurning(engine) && Math.RandomFloat01() < m_fBottleChance)
			SetFires(m_iFires & ~(1 << i));
		return true;
	}

	//------------------------------------------------------------------------------------------------
	protected void Step()
	{
		IEntity owner = GetOwner();
		SCR_DamageManagerComponent damage = SCR_DamageManagerComponent.GetDamageManager(owner);
		ADM_AirplaneControllerComponent controller = R3D_CrewAccess.ControllerOf(owner);
		if (!damage || !controller)
			return;
		if (damage.GetState() == EDamageState.DESTROYED)
		{
			SetFires(0);	// the wreck has its own
			return;
		}
		FindZones();
		int fires = m_iFires;
		foreach (int i, R3D_EngineFireEntry e : m_aEngines)
		{
			if (!e.m_HitZone)
				continue;
			ADM_EngineComponent engine = FindEngine(controller, e.m_iEngine);
			bool pulled = controller.GetSetSignal(e.m_sHandle, 0) > 0.5;
			if (pulled && engine && engine.GetEngineStatus())
			{
				engine.SetEngineStatus(false);
				controller.OnEngineStoppedByItself();
			}

			float now = 1 - e.m_HitZone.GetHealthScaled();
			int bit = 1 << i;
			if ((fires & bit) == 0)
			{
				bool hot = engine && engine.GetEngineStatus();
				if (hot && now >= m_fFireDamage && now - e.m_fDamage > HIT && Math.RandomFloat01() < m_fChance)
				{
					fires |= bit;
					e.m_fBurning = 0;
					e.m_bSpread = false;
					e.m_fOutIn = -1;
				}
			}
			else if (!Burn(e, pulled, damage, controller))
			{
				fires &= ~bit;
			}
			e.m_fDamage = 1 - e.m_HitZone.GetHealthScaled();
		}
		SetFires(fires);
		Refill(controller);
	}

	//! Server: the hit zones and their damage so far, as soon as they are there
	protected void FindZones()
	{
		SCR_DamageManagerComponent damage = SCR_DamageManagerComponent.GetDamageManager(GetOwner());
		if (!damage)
			return;
		foreach (R3D_EngineFireEntry e : m_aEngines)
		{
			if (e.m_HitZone)
				continue;
			e.m_HitZone = damage.GetHitZoneByName(e.m_sHitZone);
			if (e.m_HitZone)
				e.m_fDamage = 1 - e.m_HitZone.GetHealthScaled();
		}
	}

	protected static ADM_EngineComponent FindEngine(ADM_AirplaneControllerComponent controller, int number)
	{
		foreach (ADM_EngineComponent engine : controller.GetEngines())
		{
			if (engine.GetIndex() == number)
				return engine;
		}
		return null;
	}

	//! One step of a fire; false when it is out
	protected bool Burn(R3D_EngineFireEntry e, bool pulled, SCR_DamageManagerComponent damage, ADM_AirplaneControllerComponent controller)
	{
		e.m_fBurning += STEP;
		if (!pulled)
			e.m_fOutIn = -1;	// fuel is back
		else if (e.m_fOutIn < 0)
			e.m_fOutIn = m_fStarveTime;
		if (e.m_fOutIn >= 0)
		{
			e.m_fOutIn -= STEP;
			if (e.m_fOutIn <= 0)
			{
				e.m_fOutIn = -1;
				return false;
			}
		}
		if (e.m_HitZone.GetHealth() > 0)
			e.m_HitZone.HandleDamage(e.m_HitZone.GetMaxHealth() * m_fBurnRate * STEP, EDamageType.TRUE, null);
		if (m_fSpreadTime > 0 && !pulled && !e.m_bSpread && e.m_fBurning >= m_fSpreadTime)
		{
			e.m_bSpread = true;
			SCR_FlammableHitZone hull = SCR_FlammableHitZone.Cast(damage.GetHitZoneByName(m_sSpreadTo));
			if (hull)
				hull.SetFireState(SCR_EBurningState.BURNING);
		}
		if (m_fAITime > 0 && e.m_fBurning >= m_fAITime && R3D_CrewAccess.IsFlownByAI(GetOwner()))
		{
			if (!pulled)
				controller.Rpc_Server_SetSignalValue(e.m_sHandle, 1);
			else if (Math.Mod(e.m_fBurning, 5) < STEP && Discharge(e.m_iEngine))
				return IsBurning(e.m_iEngine);
		}
		return true;
	}

	//! New bottles once the aircraft stands with engines and power off for a while
	protected void Refill(ADM_AirplaneControllerComponent controller)
	{
		if (m_iUsed == 0)
			return;
		if (m_iFires != 0 || controller.GetPowerStatus() || controller.IsAnyEngineOn() || R3D_CrewAccess.IsMoving(GetOwner()))
		{
			m_fParked = 0;
			return;
		}
		m_fParked += STEP;
		if (m_fParked < REFILL_TIME)
			return;
		m_fParked = 0;
		m_iUsed = 0;
		m_iTurned = 0;
		Replication.BumpMe();
		ShowTurns();
	}

	//! For the anim graph: local signal FireTurns, two bits for each entry (the first bottle, the second)
	protected void ShowTurns()
	{
		SignalsManagerComponent signals = SignalsManagerComponent.Cast(GetOwner().FindComponent(SignalsManagerComponent));
		if (System.IsConsoleApp() || !signals || !m_aEngines)
			return;
		signals.SetSignalValue(signals.AddOrFindSignal("FireTurns"), m_iTurned);
	}

	//------------------------------------------------------------------------------------------------
	protected void ShowFires()
	{
		if (System.IsConsoleApp() || !m_aEngines || m_sFire.IsEmpty())
			return;
		foreach (int i, R3D_EngineFireEntry e : m_aEngines)
		{
			bool on = (m_iFires & (1 << i)) != 0;
			if (on && !e.m_Fire)
			{
				ParticleEffectEntitySpawnParams params = new ParticleEffectEntitySpawnParams();
				params.Transform[3] = e.m_vPlace;
				params.Parent = GetOwner();
				params.UseFrameEvent = true;
				e.m_Fire = ParticleEffectEntity.SpawnParticleEffect(m_sFire, params);
			}
			else if (!on && e.m_Fire)
			{
				SCR_ParticleHelper.StopParticleEmissionAndLights(e.m_Fire);
				e.m_Fire = null;
			}
		}
	}

	override bool TextField(string f, out string text)
	{
		if (f == "BOTTLES")
		{
			text = GetBottlesLeft().ToString();
			return true;
		}
		if (!f.StartsWith("FIRE") || !m_aEngines)
			return false;
		text = "";
		if (f == "FIRE")
		{
			foreach (int i, R3D_EngineFireEntry e : m_aEngines)
			{
				if ((m_iFires & (1 << i)) == 0)
					continue;
				text = string.Format("FIRE ENG %1", e.m_iEngine);
				return true;
			}
			return true;
		}
		if (f.Length() < 6)
			return false;
		int engine = f.Substring(5, f.Length() - 5).ToInt();
		if (IsBurning(engine))
			text = "FIRE";
		else if (IsHandlePulled(engine))
			text = "OFF";
		return true;
	}
}

//! Discharges an extinguisher bottle into an engine whose fire handle is pulled. The handle itself is a R3D_SignalToggleAction.
class R3D_ExtinguisherAction : ScriptedUserAction
{
	[Attribute("1", UIWidgets.EditBox, "Number of the engine")]
	protected int m_iEngine;

	protected R3D_EngineFireComponent m_Fire;

	override void Init(IEntity pOwnerEntity, GenericComponent pManagerComponent)
	{
		m_Fire = R3D_EngineFireComponent.Cast(pOwnerEntity.FindComponent(R3D_EngineFireComponent));
	}

	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		if (m_Fire && R3D_CrewAccess.TakeAction(pOwnerEntity))
			m_Fire.Discharge(m_iEngine);
	}

	override bool GetActionNameScript(out string outName)
	{
		if (!m_Fire || !GetUIInfo())
			return false;
		outName = string.Format("%1 (%2 left)", WidgetManager.Translate(GetUIInfo().GetName()), m_Fire.GetBottlesLeft());
		return true;
	}

	override bool CanBePerformedScript(IEntity user)
	{
		string why = R3D_CrewAccess.WhyNot(GetOwner(), user, R3D_ECrewRole.CREW);
		if (why.IsEmpty() && !m_Fire)
			why = "#R3D-UI_NotAvailable";
		if (why.IsEmpty() && !m_Fire.IsHandlePulled(m_iEngine))
			why = "Pull the fire handle first";
		if (why.IsEmpty() && m_Fire.GetBottlesLeft() == 0)
			why = "Bottles empty";
		if (why.IsEmpty())
			return true;
		SetCannotPerformReason(why);
		return false;
	}
}
