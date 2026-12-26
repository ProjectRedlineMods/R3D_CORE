//! One material of the aircraft's own model and its darker versions
[BaseContainerProps(), SCR_BaseContainerCustomTitleField("m_sMaterial")]
class R3D_DimmedMaterial
{
	[Attribute("", UIWidgets.EditBox, "Material name in the model, e.g. a10a_gauge_face")]
	string m_sMaterial;

	[Attribute("", UIWidgets.ResourcePickerThumbnail, "Darker versions, from dark (level 0) up to the last one below full brightness. Full brightness is the model's own material", "emat")]
	ref array<ResourceName> m_aSteps;
}

//! Materials on one knob
[BaseContainerProps(), SCR_BaseContainerCustomTitleField("m_sLevelSignal")]
class R3D_DimmedMaterialGroup
{
	[Attribute("", UIWidgets.EditBox, "Signal with the brightness (0..1), stepped by a R3D_MFDBrightnessAction with the same name, e.g. FlightInstruments")]
	string m_sLevelSignal;

	[Attribute("1", UIWidgets.Slider, "Brightness until the crew has used the knob. Give the actions the same value in m_fDefault", "0 1 0.05")]
	float m_fDefault;

	[Attribute("", UIWidgets.Object, "The materials")]
	ref array<ref R3D_DimmedMaterial> m_aMaterials;

	float m_fShown = -1;	// brightness last set, -1: none yet
}

[ComponentEditorProps(category: "R3D/Aircraft", description: "Dims glowing materials of the aircraft's own model, e.g. gauge faces, in steps")]
class R3D_MaterialDimmerComponentClass : R3D_AircraftFrameComponentClass
{
}

//------------------------------------------------------------------------------------------------
//! Gauges the crew can dim although their faces are part of the aircraft's model. (A separate model in a slot is dimmed
//! without steps by R3D_PanelLampsComponent.) Each step swaps the glowing materials for darker versions; without electrical
//! power they are dark. The level is replicated by the airplane controller; every machine that draws swaps for itself, only
//! while a camera is near and the level has changed. Material assignments of the prefab (paint variants) are kept.
class R3D_MaterialDimmerComponent : R3D_AircraftFrameComponent
{
	[Attribute("40", UIWidgets.EditBox, "Updated while a camera is within this distance of the aircraft's origin, m")]
	protected float m_fRange;

	[Attribute("", UIWidgets.Object, "Groups, one per knob")]
	protected ref array<ref R3D_DimmedMaterialGroup> m_aGroups;

	protected ADM_AirplaneControllerComponent m_Controller;
	protected float m_fTimer;
	protected ref map<string, string> m_mAssigned;	// material assignments of the prefab

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		if (System.IsConsoleApp() || !GetGame().InPlayMode() || !m_aGroups || m_aGroups.IsEmpty())
			return;
		SetEventMask(owner, EntityEvent.FRAME);
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		m_fTimer -= timeSlice;
		if (m_fTimer > 0)
			return;
		m_fTimer = 0.1;

		CameraManager cams = GetGame().GetCameraManager();
		if (!cams || !cams.CurrentCamera() || vector.DistanceSq(cams.CurrentCamera().GetOrigin(), owner.GetOrigin()) > m_fRange * m_fRange)
			return;
		if (!m_Controller)
			m_Controller = ADM_AirplaneControllerComponent.Cast(owner.FindComponent(ADM_AirplaneControllerComponent));
		bool power = m_Controller && m_Controller.GetPowerStatus();
		bool changed;
		foreach (R3D_DimmedMaterialGroup group : m_aGroups)
		{
			float level = 0;
			if (power)
				level = Math.Clamp(m_Controller.GetSetSignal(group.m_sLevelSignal, group.m_fDefault), 0, 1);
			if (level == group.m_fShown)
				continue;
			group.m_fShown = level;
			changed = true;
		}
		if (changed)
			Swap(owner);
	}

	//------------------------------------------------------------------------------------------------
	//! All swaps of the model go in one call: each call starts again from the model's own materials
	protected void Swap(IEntity owner)
	{
		VObject model = owner.GetVObject();
		if (!model)
			return;
		if (!m_mAssigned)
			ReadAssigned(owner);
		string names[256];
		int count = model.GetMaterials(names);
		map<string, string> swaps = new map<string, string>();
		bool found;
		for (int i = 0; i < count; i++)
		{
			string to;
			if (m_mAssigned.Find(names[i], to))
				swaps.Set(names[i], to);
			foreach (R3D_DimmedMaterialGroup group : m_aGroups)
			{
				if (!group.m_aMaterials)
					continue;
				foreach (R3D_DimmedMaterial material : group.m_aMaterials)
				{
					if (material.m_sMaterial != names[i] || !material.m_aSteps || material.m_aSteps.IsEmpty())
						continue;
					found = true;
					int step = Math.Round(group.m_fShown * material.m_aSteps.Count());
					if (step < material.m_aSteps.Count())
						swaps.Set(names[i], material.m_aSteps[step]);
				}
			}
		}
		if (!found)		// e.g. the wreck model
			return;
		string remap;
		foreach (string from, string target : swaps)
			remap += string.Format("$remap '%1' '%2';", from, target);
		owner.SetObject(model, remap);
	}

	protected void ReadAssigned(IEntity owner)
	{
		m_mAssigned = new map<string, string>();
		EntityPrefabData data = owner.GetPrefabData();
		if (!data || !data.GetPrefab())
			return;
		IEntityComponentSource mesh = SCR_BaseContainerTools.FindComponentSource(data.GetPrefab().ToEntitySource(), "MeshObject");
		if (!mesh)
			return;
		BaseContainerList list = mesh.GetObjectArray("Materials");
		if (!list)
			return;
		for (int i = 0; i < list.Count(); i++)
		{
			string from;
			ResourceName to;
			BaseContainer entry = list.Get(i);
			if (entry.Get("SourceMaterial", from) && entry.Get("AssignedMaterial", to) && !to.IsEmpty())
				m_mAssigned.Set(from, to);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! for tests: the brightness a group shows (-1: no such group, or not set yet)
	float GetShownLevel(string signal)
	{
		foreach (R3D_DimmedMaterialGroup group : m_aGroups)
		{
			if (group.m_sLevelSignal == signal)
				return group.m_fShown;
		}
		return -1;
	}
}
