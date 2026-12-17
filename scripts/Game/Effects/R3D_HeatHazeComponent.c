[ComponentEditorProps(category: "R3D/Effects", description: "Heat-haze plume mesh: sets its mesh and refractive material, scrolls the material's texture (Refs), picks a strength level")]
class R3D_HeatHazeComponentClass : ScriptComponentClass
{
}

//! Heat-haze (exhaust shimmer) plume entity, client-side only (Arma Reforger).
//! The material (MatPBRBasicGlass, nearly zero alpha, refraction from a tileable normal map) reads m_fScrollV and
//! m_fScrollU through its TCModShift Refs ("R3D_HeatHazeComponent.m_fScrollV"): that scroll is what makes the
//! shimmer run downstream. RefractionIntensity cannot be bound to script (a Refs entry for it had no effect in game),
//! so the strength steps between m_aLevelMaterials (weak .. strong). R3D_ExhaustHeatComponent on the aircraft spawns
//! these, places, stretches and turns them to the camera every frame and sets SetStrength from the engine's thrust.
class R3D_HeatHazeComponent : ScriptComponent
{
	[Attribute("", UIWidgets.ResourceNamePicker, "Plume mesh (1 m long along +Z, nozzle end at the origin, radius 0.5 there)", "xob")]
	ResourceName m_Model;

	[Attribute("", UIWidgets.ResourceNamePicker, "Refractive material put on every material slot of the mesh (used when no level materials are set)", "emat")]
	ResourceName m_Material;

	[Attribute(desc: "Materials from weak to strong refraction, chosen by strength (equal bands)", uiwidget: UIWidgets.ResourceAssignArray, params: "emat")]
	ref array<ResourceName> m_aLevelMaterials;

	[Attribute("1.5", UIWidgets.EditBox, "Texture scroll downstream, texture lengths per second at full strength")]
	float m_fScrollSpeed;

	[Attribute("0.35", UIWidgets.EditBox, "Share of the scroll speed kept at zero strength (idle)")]
	float m_fScrollIdle;

	[Attribute("0", UIWidgets.EditBox, "Slow sideways drift of the texture, per second")]
	float m_fDriftSpeed;

	// --- read by the material every frame (Refs). Keep the names: the .emat files refer to them.
	float m_fScrollV;
	float m_fScrollU;

	protected float m_fStrength;
	protected float m_fSpin;
	protected int m_iLevel = -1;
	protected ResourceName m_CurrentModel;

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		if (System.IsConsoleApp())
			return;
		m_fScrollV = Math.RandomFloat01();	// engines do not shimmer in step
		m_fScrollU = Math.RandomFloat01();
		if (m_aLevelMaterials && !m_aLevelMaterials.IsEmpty())
			SetStrength(0);
		else
			ApplyLook(owner, m_Model, m_Material);
		SetEventMask(owner, EntityEvent.FRAME);
	}

	//------------------------------------------------------------------------------------------------
	//! Mesh + material (remapped onto every slot of the mesh)
	void ApplyLook(IEntity owner, ResourceName model, ResourceName material)
	{
		if (model.IsEmpty())
			return;
		Resource res = Resource.Load(model);
		if (!res || !res.IsValid())
		{
			Print("R3D_HeatHazeComponent: mesh not found " + model, LogLevel.WARNING);
			return;
		}
		VObject obj = res.GetResource().ToVObject();
		string remap;
		if (!material.IsEmpty())
		{
			string mats[64];
			int n = obj.GetMaterials(mats);
			for (int i = 0; i < n; i++)
				remap += string.Format("$remap '%1' '%2';", mats[i], material);
		}
		owner.SetObject(obj, remap);
		m_CurrentModel = model;
	}

	//------------------------------------------------------------------------------------------------
	//! 0 = idle, 1 = full power. Steps the material between the level materials (small hysteresis, so it does
	//! not flicker on a band edge).
	void SetStrength(float s)
	{
		m_fStrength = Math.Clamp(s, 0, 1);
		if (!m_aLevelMaterials || m_aLevelMaterials.IsEmpty())
			return;
		int n = m_aLevelMaterials.Count();
		int want = Math.Clamp(Math.Floor(m_fStrength * n), 0, n - 1);
		if (m_iLevel >= 0 && want != m_iLevel)
		{
			float edge = m_iLevel * 1.0 / n;
			if (want > m_iLevel)
				edge = (m_iLevel + 1) * 1.0 / n;
			if (Math.AbsFloat(m_fStrength - edge) < 0.04)
				want = m_iLevel;
		}
		if (want == m_iLevel)
			return;
		m_iLevel = want;
		ResourceName model = m_CurrentModel;
		if (model.IsEmpty())
			model = m_Model;
		ApplyLook(GetOwner(), model, m_aLevelMaterials[want]);
	}

	float GetStrength()
	{
		return m_fStrength;
	}

	int GetLevel()
	{
		return m_iLevel;
	}

	//! Accumulated roll angle (deg) for owners that roll a cone about its axis (static-texture variant)
	float GetSpin()
	{
		return m_fSpin;
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		float speed = m_fScrollSpeed * Math.Lerp(m_fScrollIdle, 1, m_fStrength);
		// texture V runs from the nozzle (0) to the tail (1): moving the pattern downstream lowers the offset
		m_fScrollV = Math.Mod(m_fScrollV - speed * timeSlice + 1000, 1);
		m_fScrollU = Math.Mod(m_fScrollU + m_fDriftSpeed * timeSlice, 1);
		m_fSpin = Math.Mod(m_fSpin + 40 * speed * timeSlice, 360);
	}
}
