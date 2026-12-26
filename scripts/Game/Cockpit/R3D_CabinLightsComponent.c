//! One light of the cabin or cockpit
[BaseContainerProps(), SCR_BaseContainerCustomTitleField("m_vOffset")]
class R3D_CabinLight
{
	[Attribute("0 0 0", UIWidgets.EditBox, "Place on the aircraft (right, up, forward), m")]
	vector m_vOffset;

	[Attribute("0 -90 0", UIWidgets.EditBox, "Direction: yaw, pitch, roll in degrees. Pitch -90 shines straight down")]
	vector m_vAngles;

	[Attribute("2.5", UIWidgets.EditBox, "Reach, m. Keep it inside the cabin")]
	float m_fRadius;

	[Attribute("130", UIWidgets.EditBox, "Cone, degrees")]
	float m_fCone;

	[Attribute("1", UIWidgets.EditBox, "Light value at full brightness; one more is twice the light")]
	float m_fLV;

	[Attribute("1", UIWidgets.CheckBox, "Casts shadows. Without them the light goes through walls, floor and seats")]
	bool m_bShadows;

	LightEntity m_Light;
}

//! Lights of one colour on one knob
[BaseContainerProps(), SCR_BaseContainerCustomTitleField("m_sLevelSignal")]
class R3D_CabinLightGroup
{
	[Attribute("", UIWidgets.EditBox, "Signal with the brightness (0..1), stepped by a R3D_MFDBrightnessAction with the same name, e.g. FloodLighting")]
	string m_sLevelSignal;

	[Attribute("0", UIWidgets.Slider, "Brightness until the crew has used the knob. Give the actions the same value in m_fDefault", "0 1 0.05")]
	float m_fDefault;

	[Attribute("1 1 1 1", UIWidgets.ColorPicker, "Colour of the light")]
	ref Color m_Color;

	[Attribute("", UIWidgets.Object, "The lights")]
	ref array<ref R3D_CabinLight> m_aLights;

	float m_fShown = -1;	// brightness last set, -1: none yet
}

[ComponentEditorProps(category: "R3D/Aircraft", description: "Real lights in the cabin or cockpit that the crew can dim")]
class R3D_CabinLightsComponentClass : R3D_AircraftFrameComponentClass
{
}

//------------------------------------------------------------------------------------------------
//! Lights the crew can dim. The level is replicated by the airplane controller, once per use of the knob. Every machine
//! that draws makes its own lights from it, the first time they are needed and only while a camera is near; a dedicated
//! server makes none. They need electrical power.
class R3D_CabinLightsComponent : R3D_AircraftFrameComponent
{
	[Attribute("{6C1C0A1B2D3E0001}Prefabs/Vehicles/Core/Lights/R3D_CabinLight.et", UIWidgets.ResourceNamePicker, "Light prefab (a dynamic spot LightEntity)", "et")]
	protected ResourceName m_LightPrefab;

	[Attribute("40", UIWidgets.EditBox, "Lit while a camera is within this distance of the aircraft's origin, m")]
	protected float m_fRange;

	[Attribute("", UIWidgets.Object, "Light groups, one per knob")]
	protected ref array<ref R3D_CabinLightGroup> m_aGroups;

	protected ADM_AirplaneControllerComponent m_Controller;
	protected float m_fTimer;

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		if (System.IsConsoleApp() || !GetGame().InPlayMode() || !m_aGroups || m_aGroups.IsEmpty())
			return;
		SetEventMask(owner, EntityEvent.FRAME);
	}

	override void OnDelete(IEntity owner)
	{
		if (m_aGroups)
		{
			foreach (R3D_CabinLightGroup group : m_aGroups)
			{
				if (!group.m_aLights)
					continue;
				foreach (R3D_CabinLight l : group.m_aLights)
				{
					if (l.m_Light)
						SCR_EntityHelper.DeleteEntityAndChildren(l.m_Light);
				}
			}
		}
		super.OnDelete(owner);
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		m_fTimer -= timeSlice;
		if (m_fTimer > 0)
			return;
		m_fTimer = 0.1;

		if (!m_Controller)
			m_Controller = ADM_AirplaneControllerComponent.Cast(owner.FindComponent(ADM_AirplaneControllerComponent));
		bool lit = m_Controller && m_Controller.GetPowerStatus() && IsCameraNear(owner);
		foreach (R3D_CabinLightGroup group : m_aGroups)
		{
			float level = 0;
			if (lit)
				level = Math.Clamp(m_Controller.GetSetSignal(group.m_sLevelSignal, group.m_fDefault), 0, 1);
			if (level != group.m_fShown)
				Show(group, level);
		}
	}

	protected bool IsCameraNear(IEntity owner)
	{
		CameraManager cams = GetGame().GetCameraManager();
		if (!cams || !cams.CurrentCamera())
			return false;
		return vector.DistanceSq(cams.CurrentCamera().GetOrigin(), owner.GetOrigin()) <= m_fRange * m_fRange;
	}

	//------------------------------------------------------------------------------------------------
	protected void Show(R3D_CabinLightGroup group, float level)
	{
		group.m_fShown = level;
		if (!group.m_aLights || !group.m_Color)
			return;
		float dim = Math.Pow(level, 2.2);	// even steps for the eye, as on the screens and the lettering
		Color color = new Color(group.m_Color.R() * dim, group.m_Color.G() * dim, group.m_Color.B() * dim, 1);
		foreach (R3D_CabinLight l : group.m_aLights)
		{
			if (level > 0 && !l.m_Light)
				l.m_Light = MakeLight(l);
			if (!l.m_Light)
				continue;
			if (level > 0)
				l.m_Light.SetColor(color, l.m_fLV);
			l.m_Light.SetEnabled(level > 0);
		}
	}

	//! A light of this machine only, riding on the aircraft
	protected LightEntity MakeLight(R3D_CabinLight l)
	{
		Resource res = Resource.Load(m_LightPrefab);
		if (!res || !res.IsValid())
			return null;
		IEntity owner = GetOwner();
		EntitySpawnParams sp = new EntitySpawnParams();
		sp.TransformMode = ETransformMode.WORLD;
		owner.GetTransform(sp.Transform);
		sp.Transform[3] = owner.CoordToParent(l.m_vOffset);
		LightEntity light = LightEntity.Cast(GetGame().SpawnEntityPrefabLocal(res, owner.GetWorld(), sp));
		if (!light)
			return null;
		owner.AddChild(light, -1, EAddChildFlags.AUTO_TRANSFORM);
		vector local[4];
		Math3D.AnglesToMatrix(l.m_vAngles, local);
		local[3] = l.m_vOffset;
		light.SetLocalTransform(local);
		light.SetRadius(l.m_fRadius);
		light.SetConeAngle(l.m_fCone);
		light.SetCastShadow(l.m_bShadows);
		return light;
	}

	//------------------------------------------------------------------------------------------------
	//! for tests: lights burning on this machine, and the brightness a group shows (-1: no such group)
	int CountLit()
	{
		int n;
		foreach (R3D_CabinLightGroup group : m_aGroups)
		{
			foreach (R3D_CabinLight l : group.m_aLights)
			{
				if (l.m_Light && l.m_Light.IsEnabled())
					n++;
			}
		}
		return n;
	}

	float GetShownLevel(string signal)
	{
		foreach (R3D_CabinLightGroup group : m_aGroups)
		{
			if (group.m_sLevelSignal == signal)
				return group.m_fShown;
		}
		return -1;
	}

	array<ref R3D_CabinLightGroup> GetGroups()
	{
		return m_aGroups;
	}
}
