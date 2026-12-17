[BaseContainerProps()]
class R3D_ExhaustHeatEntry
{
	[Attribute("1", UIWidgets.EditBox, "Engine index (ADM_EngineComponent m_EngIndex) whose thrust drives this plume")]
	int m_iEngineIndex;

	[Attribute(desc: "Nozzle exit: origin at the centre of the exit, +Z pointing downstream (aft)")]
	ref PointInfo m_Nozzle;

	[Attribute("0.35", UIWidgets.EditBox, "Nozzle exit radius in m: the plume starts this wide")]
	float m_fRadius;

	[Attribute("", UIWidgets.ResourceNamePicker, "Plume prefab (R3D_HeatHazeComponent); empty = the component's default", "et")]
	ResourceName m_Plume;

	[Attribute("0", UIWidgets.EditBox, "Extra length multiplier for this engine (0 = 1)")]
	float m_fLengthMul;

	ADM_EngineComponent m_Engine;
	IEntity m_Ent;
	R3D_HeatHazeComponent m_Haze;
	float m_fLevel;
	vector m_vMat[4];
	bool m_bHasMat;
}

class R3D_ExhaustHeatComponentClass : R3D_AircraftFrameComponentClass
{
}

//! Exhaust heat haze (Arma Reforger): a nearly invisible refractive plume behind each engine nozzle, client-side only.
//! For every entry it spawns a local R3D_HeatPlume entity, attaches it to the aircraft at the nozzle, and every frame
//! stretches it with the engine's thrust (length idle..full, the far end widening a little) and passes the thrust on
//! as the shimmer strength (scroll speed, refraction). Hidden with the engine off, beyond m_fMaxDistance from the
//! camera, and on dedicated servers. Built on R3D_AircraftFrameComponent so passengers and remote clients see it too.
class R3D_ExhaustHeatComponent : R3D_AircraftFrameComponent
{
	[Attribute(desc: "One entry per engine nozzle")]
	ref array<ref R3D_ExhaustHeatEntry> m_aPlumes;

	[Attribute("{912E832D0822BF28}Prefabs/Effects/R3D_ExhaustHeat/R3D_HeatPlume.et", UIWidgets.ResourceNamePicker, "Default plume prefab", "et")]
	ResourceName m_DefaultPlume;

	[Attribute("6", UIWidgets.EditBox, "Plume length at idle, in nozzle diameters")]
	float m_fLengthIdle;

	[Attribute("16", UIWidgets.EditBox, "Plume length at full thrust, in nozzle diameters")]
	float m_fLengthFull;

	[Attribute("1", UIWidgets.EditBox, "Width multiplier at idle (1 = starts exactly at the nozzle radius)")]
	float m_fWidthIdle;

	[Attribute("1.15", UIWidgets.EditBox, "Width multiplier at full thrust")]
	float m_fWidthFull;

	[Attribute("0.12", UIWidgets.EditBox, "Shimmer level while the engine runs at idle (0..1)")]
	float m_fIdleLevel;

	[Attribute("0.8", UIWidgets.EditBox, "Seconds for the plume to follow a thrust change (spool lag)")]
	float m_fResponse;

	[Attribute("1", UIWidgets.Slider, "Strength scale: the shimmer level times this picks the level material (big nozzles and long plumes look right lower)", "0 2 0.05")]
	protected float m_fStrengthScale;

	[Attribute("1", UIWidgets.CheckBox, "Turn the plume about its axis to face the camera (flat strip mesh: never seen edge-on, which renders a dark rim on a cone)")]
	bool m_bFaceCamera;

	[Attribute("0", UIWidgets.CheckBox, "Roll the plume about its axis (static-texture materials without a scroll; ignored with m_bFaceCamera)")]
	bool m_bSpin;

	[Attribute("400", UIWidgets.EditBox, "Hide the plumes farther than this from the camera (m)")]
	float m_fMaxDistance;

	protected bool m_bReady;
	protected float m_fTestTarget = -1;	// test hook (SetTestTarget): level used instead of the engines' thrust
	protected bool m_bTestHidden;	// test hook (SetTestHidden): plumes hidden for reference pictures

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		if (System.IsConsoleApp() || !m_aPlumes || m_aPlumes.IsEmpty())
			return;
		SetEventMask(owner, EntityEvent.FRAME);
	}

	//------------------------------------------------------------------------------------------------
	override void OnDelete(IEntity owner)
	{
		if (m_aPlumes)
		{
			foreach (R3D_ExhaustHeatEntry e : m_aPlumes)
			{
				if (e.m_Ent)
					SCR_EntityHelper.DeleteEntityAndChildren(e.m_Ent);
			}
		}
		super.OnDelete(owner);
	}

	//------------------------------------------------------------------------------------------------
	protected void Setup(IEntity owner)
	{
		array<Managed> found = {};
		owner.FindComponents(ADM_EngineComponent, found);
		foreach (R3D_ExhaustHeatEntry e : m_aPlumes)
		{
			foreach (Managed m : found)
			{
				ADM_EngineComponent engine = ADM_EngineComponent.Cast(m);
				if (engine && engine.GetIndex() == e.m_iEngineIndex)
					e.m_Engine = engine;
			}
			if (e.m_Nozzle)
			{
				e.m_Nozzle.Init(owner);
				e.m_Nozzle.GetModelTransform(e.m_vMat);
				e.m_bHasMat = true;
			}
			ResourceName prefab = e.m_Plume;
			if (prefab.IsEmpty())
				prefab = m_DefaultPlume;
			Resource res = Resource.Load(prefab);
			if (!res || !res.IsValid())
			{
				Print("R3D_ExhaustHeatComponent: plume prefab not found " + prefab, LogLevel.WARNING);
				continue;
			}
			EntitySpawnParams sp = new EntitySpawnParams();
			sp.TransformMode = ETransformMode.WORLD;
			owner.GetWorldTransform(sp.Transform);
			e.m_Ent = GetGame().SpawnEntityPrefabLocal(res, owner.GetWorld(), sp);
			if (!e.m_Ent)
				continue;
			// no AddChild: a child GenericEntity without a hierarchy took its local transform as world
			// (plumes ended up at the map origin); EOnFrame places each plume in world space instead
			e.m_Haze = R3D_HeatHazeComponent.Cast(e.m_Ent.FindComponent(R3D_HeatHazeComponent));
		}
		m_bReady = true;
	}

	//------------------------------------------------------------------------------------------------
	//! Shimmer level 0..1 the engine asks for: 0 with the engine off, idle level at idle, 1 at full thrust.
	//! Reverse thrust (C-130) still heats: the magnitude counts, the plume never points forward.
	protected float Target(ADM_EngineComponent engine)
	{
		if (m_fTestTarget >= 0)
			return m_fTestTarget;
		if (!engine || !engine.GetEngineStatus())
			return 0;
		float t = Math.Max(Math.AbsFloat(engine.GetThrustFraction()), Math.AbsFloat(engine.GetPower()));
		float spool = 1;
		if (engine.GetMinRPM() > 0)
			spool = Math.Clamp(engine.GetRPM() / engine.GetMinRPM(), 0, 1);
		return spool * Math.Lerp(m_fIdleLevel, 1, Math.Clamp(t, 0, 1));
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		if (!m_bReady)
			Setup(owner);

		vector ownerMat[4];
		owner.GetWorldTransform(ownerMat);
		vector camLocal = vector.Zero;
		bool far = false;
		CameraManager cm = GetGame().GetCameraManager();
		if (cm && cm.CurrentCamera())
		{
			vector cam[4];
			cm.CurrentCamera().GetWorldTransform(cam);
			far = vector.DistanceSq(cam[3], owner.GetOrigin()) > m_fMaxDistance * m_fMaxDistance;
			camLocal = owner.CoordToLocal(cam[3]);
		}

		far = far || m_bTestHidden;
		float k = 1;
		if (m_fResponse > 0)
			k = Math.Clamp(timeSlice / m_fResponse, 0, 1);
		foreach (R3D_ExhaustHeatEntry e : m_aPlumes)
		{
			if (!e.m_Ent || !e.m_bHasMat)
				continue;
			e.m_fLevel += (Target(e.m_Engine) - e.m_fLevel) * k;
			bool show = !far && e.m_fLevel > 0.01;
			if (!show)
			{
				e.m_Ent.ClearFlags(EntityFlags.VISIBLE, false);
				continue;
			}
			e.m_Ent.SetFlags(EntityFlags.VISIBLE, false);

			// thrust above idle (0..1) stretches the plume; the level itself drives the shimmer
			float above = Math.Clamp((e.m_fLevel - m_fIdleLevel) / Math.Max(1 - m_fIdleLevel, 0.01), 0, 1);
			float lenMul = 1;
			if (e.m_fLengthMul > 0)
				lenMul = e.m_fLengthMul;
			float diameter = 2 * e.m_fRadius;
			// mesh: radius 0.5 at the nozzle, 1 at the far end, 1 m long
			float width = diameter * Math.Lerp(m_fWidthIdle, m_fWidthFull, above);
			float length = diameter * Math.Lerp(m_fLengthIdle, m_fLengthFull, above) * lenMul * Math.Clamp(e.m_fLevel / Math.Max(m_fIdleLevel, 0.01), 0.3, 1);

			vector m[4];
			vector rx = e.m_vMat[0];
			vector ry = e.m_vMat[1];
			vector rz = e.m_vMat[2];
			float len = length;
			float viewScale = 1;
			vector origin = e.m_vMat[3];
			if (m_bFaceCamera)
			{
				// stretched billboard: the strip faces the camera fully (glass refraction turns black when
				// seen edge-on) and runs along the plume axis as the camera sees it; the projected length
				// keeps the same screen footprint, never shorter than the width (view down the axis)
				vector axis = e.m_vMat[2];
				vector toCam = camLocal - e.m_vMat[3];
				if (toCam.LengthSq() > 0.0001)
				{
					ry = toCam.Normalized();
					vector along = axis - ry * vector.Dot(axis, ry);
					float sinA = along.Length();
					if (sinA > 0.05)
						rz = along * (1 / sinA);
					else
						rz = e.m_vMat[1] - ry * vector.Dot(e.m_vMat[1], ry);	// straight down the axis
					rz.Normalize();
					rx = ry * rz;
					len = Math.Max(length * sinA, width);
					// near straight down the axis a long plume piles all its shimmer into one small spot:
					// centre the strip on the nozzle within ~15 deg, weaken it to 0.3x within 5 deg (1x from 20 deg)
					if (sinA < 0.26)
						origin = origin - rz * (len * 0.5 * (1 - sinA / 0.26));
					viewScale = Math.Lerp(0.3, 1, Math.Clamp((sinA - 0.087) / (0.342 - 0.087), 0, 1));
				}
			}
			else if (m_bSpin && e.m_Haze)
			{
				float a = e.m_Haze.GetSpin() * Math.DEG2RAD;
				float c = Math.Cos(a);
				float s = Math.Sin(a);
				rx = e.m_vMat[0] * c + e.m_vMat[1] * s;
				ry = e.m_vMat[1] * c - e.m_vMat[0] * s;
			}
			m[0] = rx * width;
			m[1] = ry * width;
			m[2] = rz * len;
			m[3] = origin;
			vector wm[4];
			Math3D.MatrixMultiply4(ownerMat, m, wm);
			e.m_Ent.SetWorldTransform(wm);
			e.m_Ent.Update();
			if (e.m_Haze)
				e.m_Haze.SetStrength(e.m_fLevel * m_fStrengthScale * viewScale);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Test access. SetTestTarget(-1) gives control back to the engines.
	void SetTestTarget(float level)
	{
		m_fTestTarget = level;
	}

	void SetTestHidden(bool hidden)
	{
		m_bTestHidden = hidden;
	}

	//! Test access: material on every plume (model left as is when empty)
	void SetTestLook(ResourceName model, ResourceName material)
	{
		foreach (R3D_ExhaustHeatEntry e : m_aPlumes)
		{
			if (!e.m_Ent || !e.m_Haze)
				continue;
			ResourceName mdl = model;
			if (mdl.IsEmpty())
				mdl = e.m_Haze.m_Model;
			if (!material.IsEmpty())
				e.m_Haze.m_aLevelMaterials = null;	// fixed material from now on
			e.m_Haze.ApplyLook(e.m_Ent, mdl, material);
		}
	}

	//! Nozzle transform in the owner's model space (+Z downstream); false before setup or without a nozzle
	bool GetNozzleTransform(int i, out vector mat[4])
	{
		if (i < 0 || i >= m_aPlumes.Count() || !m_aPlumes[i].m_bHasMat)
			return false;
		for (int k = 0; k < 4; k++)
			mat[k] = m_aPlumes[i].m_vMat[k];
		return true;
	}

	int GetPlumeCount()
	{
		if (!m_aPlumes)
			return 0;
		return m_aPlumes.Count();
	}

	IEntity GetPlume(int i)
	{
		return m_aPlumes[i].m_Ent;
	}

	float GetLevel(int i)
	{
		return m_aPlumes[i].m_fLevel;
	}
}
