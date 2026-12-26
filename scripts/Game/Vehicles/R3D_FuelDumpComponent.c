//! One outlet of the fuel dump
[BaseContainerProps(), BaseContainerCustomStringTitleField("m_sSignal")]
class R3D_FuelDumpOutlet
{
	[Attribute("", UIWidgets.EditBox, "Vehicle signal of its switch (R3D_SignalToggleAction)")]
	string m_sSignal;

	[Attribute("", UIWidgets.EditBox, "Tanks it empties: their numbers in the order of the fuel manager, from 1, space separated")]
	string m_sTanks;

	[Attribute("0 0 0", UIWidgets.Coords, "Where the fuel leaves, model space")]
	vector m_vOutlet;

	ref array<int> m_aTanks = {};
	ParticleEffectEntity m_Spray;
}

[ComponentEditorProps(category: "R3D/Aircraft", description: "Lets the crew dump fuel in flight")]
class R3D_FuelDumpComponentClass : R3D_MFDTextComponentClass
{
}

//! Arma Reforger: fuel dump. While an outlet's switch is on and the aircraft flies, its tanks run down evenly to a reserve; then
//! the server switches it off again. Weight follows the fuel through R3D_AircraftMassComponent.
//! Text field: {DUMP} "DUMP" while fuel leaves the aircraft
class R3D_FuelDumpComponent : R3D_MFDTextComponent
{
	[Attribute("", UIWidgets.Object, "Outlets")]
	protected ref array<ref R3D_FuelDumpOutlet> m_aOutlets;

	[Attribute("25", UIWidgets.EditBox, "Litres a second through each outlet")]
	protected float m_fRate;

	[Attribute("0.15", UIWidgets.Slider, "Share of each tank that stays", "0 1 0.05")]
	protected float m_fReserve;

	[Attribute("40", UIWidgets.EditBox, "Slowest speed at which fuel is let out, m/s")]
	protected float m_fMinSpeed;

	[Attribute("", UIWidgets.ResourceNamePicker, "Effect at the outlet while fuel leaves it", "ptc")]
	protected ResourceName m_sSpray;

	static const float STEP = 0.5;

	[RplProp(onRplName: "ShowSprays")]
	protected int m_iFlowing;	// a bit for each outlet

	protected ref array<BaseFuelNode> m_aNodes;

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		if (!GetGame().InPlayMode() || !m_aOutlets)
			return;
		foreach (R3D_FuelDumpOutlet outlet : m_aOutlets)
		{
			array<string> tanks = {};
			outlet.m_sTanks.Split(" ", tanks, true);
			foreach (string tank : tanks)
				outlet.m_aTanks.Insert(tank.ToInt() - 1);
		}
		if (Replication.IsServer())
			GetGame().GetCallqueue().CallLater(Step, STEP * 1000, true);
	}

	override void OnDelete(IEntity owner)
	{
		if (GetGame() && GetGame().GetCallqueue())
			GetGame().GetCallqueue().Remove(Step);
		if (m_aOutlets)
		{
			foreach (R3D_FuelDumpOutlet outlet : m_aOutlets)
			{
				if (outlet.m_Spray)
					SCR_EntityHelper.DeleteEntityAndChildren(outlet.m_Spray);
			}
		}
		super.OnDelete(owner);
	}

	//------------------------------------------------------------------------------------------------
	protected bool CanFlow()
	{
		Physics ph = GetOwner().GetPhysics();
		if (!ph || ph.GetVelocity().LengthSq() < m_fMinSpeed * m_fMinSpeed)
			return false;
		SCR_DamageManagerComponent damage = SCR_DamageManagerComponent.GetDamageManager(GetOwner());
		return !damage || damage.GetState() != EDamageState.DESTROYED;
	}

	protected void Step()
	{
		ADM_AirplaneControllerComponent controller = R3D_CrewAccess.ControllerOf(GetOwner());
		if (!controller)
			return;
		int flowing;
		foreach (int i, R3D_FuelDumpOutlet outlet : m_aOutlets)
		{
			if (controller.GetSetSignal(outlet.m_sSignal, 0) < 0.5)
				continue;
			bool airborne = R3D_CrewAccess.IsAirborne(GetOwner());
			if (airborne && (!controller.GetPowerStatus() || !CanFlow()))
				continue;
			if (airborne && Drain(outlet))
				flowing |= 1 << i;
			else
				controller.Rpc_Server_SetSignalValue(outlet.m_sSignal, 0);
		}
		if (flowing == m_iFlowing)
			return;
		m_iFlowing = flowing;
		Replication.BumpMe();
		ShowSprays();
	}

	//! False once its tanks are down to the reserve
	protected bool Drain(R3D_FuelDumpOutlet outlet)
	{
		if (!m_aNodes)
		{
			SCR_FuelManagerComponent manager = SCR_FuelManagerComponent.Cast(GetOwner().FindComponent(SCR_FuelManagerComponent));
			if (!manager)
				return false;
			m_aNodes = {};
			manager.GetFuelNodesList(m_aNodes);
		}
		float spare;
		foreach (int t : outlet.m_aTanks)
		{
			if (m_aNodes.IsIndexValid(t) && m_aNodes[t])
				spare += Math.Max(m_aNodes[t].GetFuel() - m_aNodes[t].GetMaxFuel() * m_fReserve, 0);
		}
		if (spare < 1)
			return false;
		float share = Math.Min(m_fRate * STEP / spare, 1);
		foreach (int tank : outlet.m_aTanks)
		{
			if (!m_aNodes.IsIndexValid(tank) || !m_aNodes[tank])
				continue;
			float over = m_aNodes[tank].GetFuel() - m_aNodes[tank].GetMaxFuel() * m_fReserve;
			if (over > 0)
				m_aNodes[tank].SetFuel(m_aNodes[tank].GetFuel() - over * share);
		}
		return true;
	}

	bool IsFlowing()
	{
		return m_iFlowing != 0;
	}

	//------------------------------------------------------------------------------------------------
	protected void ShowSprays()
	{
		if (System.IsConsoleApp() || m_sSpray.IsEmpty() || !m_aOutlets)
			return;
		foreach (int i, R3D_FuelDumpOutlet outlet : m_aOutlets)
		{
			bool on = (m_iFlowing & (1 << i)) != 0;
			if (on && !outlet.m_Spray)
			{
				ParticleEffectEntitySpawnParams params = new ParticleEffectEntitySpawnParams();
				params.Transform[3] = outlet.m_vOutlet;
				params.Parent = GetOwner();
				params.PlayOnSpawn = true;
				params.UseFrameEvent = true;
				params.DeleteWhenStopped = true;
				outlet.m_Spray = ParticleEffectEntity.SpawnParticleEffect(m_sSpray, params);
			}
			else if (!on && outlet.m_Spray)
			{
				outlet.m_Spray.StopEmission();
				outlet.m_Spray = null;
			}
		}
	}

	override bool TextField(string f, out string text)
	{
		if (f != "DUMP")
			return false;
		text = "";
		if (IsFlowing())
			text = "DUMP";
		return true;
	}
}
