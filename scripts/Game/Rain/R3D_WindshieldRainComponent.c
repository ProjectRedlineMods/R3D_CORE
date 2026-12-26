//! R3D windshield rain (Arma Reforger, Enfusion): rain drops on aircraft glass, windshield wipers that clear the glass
//! they sweep, and drops that run aft with airspeed. Visual only, client side.
//!
//! Each rain surface is a thin overlay mesh (made by the aircraft mod, 1-2 mm outside the glass) that the component
//! spawns as a local child entity from m_sLayerPrefab. The R3D rain materials show the drops; how many show is the
//! layer's wetness (0 dry .. 1 fully beaded), applied as the alpha test bias of the entity's
//! ParametricMaterialInstanceComponent: the drop texture gives each drop a reveal value, so drops appear one by one as
//! the glass gets wetter and the biggest ones last.
//! A wiped strip is one overlay per slice of a wiper's sweep: when the blade passes the slice it is cleared and the drops
//! build up again until the next stroke. A streak layer slides its texture aft with airspeed (TCModShift through
//! R3D_RainLayerComponent) and fades in as the beads blow away.

enum R3D_ERainLayer
{
	BEADS,	//!< drops that sit on the glass; blown away by speed
	STREAK,	//!< drops running aft with the airflow; shown at speed only
	RUNOFF	//!< big drops running down the glass under their own weight; shown standing and slow
}

[BaseContainerProps(), BaseContainerCustomStringTitleField("Rain surface")]
class R3D_RainSurface
{
	[Attribute("", UIWidgets.ResourcePickerThumbnail, "Overlay mesh (.xob), modelled in the space of the aircraft (or of m_sBone)", "xob")]
	ResourceName m_sMesh;

	[Attribute("", UIWidgets.ResourcePickerThumbnail, "Optional material to use instead of the mesh's (e.g. a streak material on the same mesh)", "emat")]
	ResourceName m_sMaterial;

	[Attribute("R3D_RainDrops", UIWidgets.EditBox, "Material name in the mesh that m_sMaterial replaces")]
	string m_sMaterialSlot;

	[Attribute("", UIWidgets.EditBox, "Bone the overlay moves with (e.g. a canopy bone); empty = the aircraft itself. The mesh is modelled relative to the bone's rest position.")]
	string m_sBone;

	[Attribute("0", UIWidgets.ComboBox, "Layer type", "", ParamEnumArray.FromEnum(R3D_ERainLayer))]
	R3D_ERainLayer m_eLayer;

	[Attribute("-1", UIWidgets.EditBox, "Index in m_aWipers of the wiper that sweeps this strip; -1 = glass no blade reaches")]
	int m_iWiper;

	[Attribute("0", UIWidgets.Slider, "Start of the strip along the wiper's stroke (0 = park, 1 = end of stroke)", "0 1 0.001")]
	float m_fStrokeFrom;

	[Attribute("1", UIWidgets.Slider, "End of the strip along the wiper's stroke", "0 1 0.001")]
	float m_fStrokeTo;

	[Attribute("1", UIWidgets.EditBox, "Streak layers: texture shift along V per metre of airflow (texture tiles per metre); negative runs the other way")]
	float m_fFlowScale;

	[Attribute("1", UIWidgets.Slider, "Opacity of this layer at full effect", "0 2 0.01")]
	float m_fOpacity;

	[Attribute("1", UIWidgets.Slider, "Share of the texture's drops shown when fully wet (lower = lighter rain)", "0 1 0.01")]
	float m_fCoverage;

	[Attribute("0", UIWidgets.EditBox, "Drop life cycle (s): drops land one by one, then fade, then a new set lands elsewhere. Pair two layers with phases 0 and 0.5 for steady rain. 0 = drops stay until wiped or dried")]
	float m_fCycle;

	[Attribute("0", UIWidgets.Slider, "Where in its life cycle this layer starts (0..1)", "0 1 0.01")]
	float m_fCyclePhase;

	// runtime
	IEntity m_Entity;
	ParametricMaterialInstanceComponent m_Material;
	R3D_RainLayerComponent m_Layer;
	float m_fWet;		// 0..1
	int m_iBias = -1;	// last bias written
	int m_iCycle = -1;	// life cycle count, to move the drops when a new set lands
	float m_fCycleShown = 1;	// last life-cycle reveal and fade, held while it does not rain
	float m_fCycleOpacity = 1;
	bool m_bShown = true;
}

[BaseContainerProps(), BaseContainerCustomStringTitleField("Windshield wiper")]
class R3D_WindshieldWiper
{
	[Attribute("", UIWidgets.EditBox, "Bone of the vehicle model's own wiper arm, turned in place (preferred). Empty: spawn m_sMesh instead")]
	string m_sBone;

	[Attribute("", UIWidgets.ResourcePickerThumbnail, "Wiper arm and blade mesh (.xob), modelled around its pivot at the origin, in the park position", "xob")]
	ResourceName m_sMesh;

	[Attribute("0 0 0", UIWidgets.EditBox, "Pivot on the glass, aircraft space (m)")]
	vector m_vPivot;

	[Attribute("0 1 0", UIWidgets.EditBox, "Rotation axis, aircraft space: the glass normal at the pivot")]
	vector m_vAxis;

	[Attribute("1 0 0", UIWidgets.EditBox, "Blade direction when parked, aircraft space; the stroke turns it toward m_vSweepToward")]
	vector m_vParkDir;

	[Attribute("0 0 0", UIWidgets.EditBox, "Bone mode: direction the model's own arm points in its rest pose, aircraft space (pivot to tip). The arm is turned from there to m_vParkDir first. Zero: the rest pose is the park pose")]
	vector m_vBoneArmDir;

	[Attribute("0 1 0", UIWidgets.EditBox, "A direction the stroke turns toward (e.g. up the glass); sets which way it turns")]
	vector m_vSweepToward;

	[Attribute("98", UIWidgets.EditBox, "Stroke angle (deg)")]
	float m_fSweep;

	[Attribute("0", UIWidgets.EditBox, "Delay at the start of each cycle, as a share of the cycle (the blade rests in park a moment)")]
	float m_fPhaseOffset;

	// runtime
	IEntity m_Entity;
	TNodeId m_iBone = -1;
	vector m_vBoneAxis;	// m_vAxis in the bone's own space
	vector m_vBoneRest[3];	// rest rotation rows (model space), for the test hook
	float m_fBoneParkDeg;	// turn from the arm's rest pose to the park pose
	float m_fPhase;		// 0..1 of the current cycle
	float m_fStroke;	// 0 park .. 1 end of stroke
	float m_fPrevStroke;
	float m_fSweptMin;	// stroke range the blade covered this frame
	float m_fSweptMax;
	bool m_bRunning;
	float m_fSign = 1;
}

[ComponentEditorProps(category: "R3D/Rain", description: "Rain drops on the glass, windshield wipers, flow-back with airspeed")]
class R3D_WindshieldRainComponentClass : R3D_AircraftFrameComponentClass
{
}

class R3D_WindshieldRainComponent : R3D_AircraftFrameComponent
{
	[Attribute("{4A6F2B7C9D1E3F50}Prefabs/Rain/R3D_RainLayer.et", UIWidgets.ResourcePickerThumbnail, "Local entity for each overlay and wiper (mesh set at run time; needs ParametricMaterialInstanceComponent and R3D_RainLayerComponent)", "et")]
	protected ResourceName m_sLayerPrefab;

	[Attribute("", UIWidgets.Object, "Overlay meshes on the glass")]
	protected ref array<ref R3D_RainSurface> m_aSurfaces;

	[Attribute("0 0 0", UIWidgets.EditBox, "Moves every overlay mesh, aircraft space (m): for a longer or shorter version of an aircraft that shares the windshield")]
	protected vector m_vMeshOffset;

	[Attribute("", UIWidgets.Object, "Windshield wipers (none on aircraft without them)")]
	protected ref array<ref R3D_WindshieldWiper> m_aWipers;

	[Attribute("1.9", UIWidgets.EditBox, "Wiper cycle (park, stroke, back to park) on Slow (s)")]
	protected float m_fSlowCycle;

	[Attribute("1.05", UIWidgets.EditBox, "Wiper cycle on Fast (s)")]
	protected float m_fFastCycle;

	[Attribute("0.06", UIWidgets.EditBox, "How fast dry glass gets wet in full rain (wetness per second)")]
	protected float m_fWetRate;

	[Attribute("0.012", UIWidgets.EditBox, "How fast wet glass dries when it stops raining (per second)")]
	protected float m_fDryRate;

	[Attribute("0.06", UIWidgets.EditBox, "Extra drying of sitting beads per m/s of airspeed (they blow away)")]
	protected float m_fBlowOff;

	[Attribute("12", UIWidgets.EditBox, "Airspeed (m/s) where drops start to run aft")]
	protected float m_fFlowStart;

	[Attribute("24", UIWidgets.EditBox, "Airspeed (m/s) where beads have all turned into streaks")]
	protected float m_fFlowFull;

	[Attribute("0.35", UIWidgets.EditBox, "How fast streaks run aft compared with the airspeed (drops lag the air)")]
	protected float m_fFlowSpeedFactor;

	[Attribute("1.5", UIWidgets.EditBox, "Cap on how fast streaks run (m/s on the glass); much faster aliases on the repeating texture")]
	protected float m_fFlowMax;

	[Attribute("0.1", UIWidgets.EditBox, "How fast runoff drops run down the glass (m/s)")]
	protected float m_fRunoffSpeed;

	protected float m_fClock;	// s, drives the drop life cycles
	protected float m_fDensity;	// 0..1, how hard it has been raining lately: sets how many drops show

	[Attribute("0.15", UIWidgets.Slider, "Share of the drops shown in the lightest rain (sprinkle); heavy rain shows them all", "0 1 0.01")]
	protected float m_fLightRainDrops;

	[Attribute("1", UIWidgets.EditBox, "Sign of the UV shift that moves the drop textures along +V (texture rows downward); +1 measured in the game test")]
	protected float m_fShiftSign;

	[Attribute("0.03", UIWidgets.Slider, "Wetness left right behind the blade (a thin film)", "0 0.3 0.01")]
	protected float m_fWipeResidue;

	[Attribute("WiperMode", UIWidgets.EditBox, "Signal with the wiper switch position (0 off, 1 slow, 2 fast)")]
	protected string m_sModeSignal;

	[Attribute("80", UIWidgets.EditBox, "Camera distance beyond which the overlays are hidden and not updated (m)")]
	protected float m_fDrawDistance;

	protected SignalsManagerComponent m_Signals;
	protected ADM_FixedWingSimulation m_Sim;
	protected SCR_DamageManagerComponent m_DamageManager;
	protected bool m_bWrecked;
	protected bool m_bBuilt;
	protected bool m_bWipersBuilt;
	protected float m_fRain;			// 0..1, smoothed
	protected float m_fRainTimer;
	protected float m_fBuildTimer;
	protected bool m_bHidden;
	protected int m_iModeSignal = -1;

	// test / debug overrides
	protected float m_fForcedRain = -1;
	protected float m_fForcedSpeed = -1;

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		if (System.IsConsoleApp())
			return;
		m_Signals = SignalsManagerComponent.Cast(owner.FindComponent(SignalsManagerComponent));
		m_Sim = ADM_FixedWingSimulation.Cast(owner.FindComponent(ADM_FixedWingSimulation));
		if (m_aWipers)
		{
			foreach (R3D_WindshieldWiper w : m_aWipers)
			{
				w.m_vAxis.Normalize();
				w.m_vParkDir.Normalize();
				// stroke direction: turning the park direction a little about +axis must move it toward m_vSweepToward
				vector turned = RotateAbout(w.m_vParkDir, w.m_vAxis, 5);
				if (vector.Dot(turned - w.m_vParkDir, w.m_vSweepToward) < 0)
					w.m_fSign = -1;
			}
		}
		SetEventMask(owner, EntityEvent.FRAME);
	}

	//------------------------------------------------------------------------------------------------
	override void OnDelete(IEntity owner)
	{
		DeleteLayers();
		super.OnDelete(owner);
	}

	//------------------------------------------------------------------------------------------------
	protected void DeleteLayers()
	{
		if (m_aSurfaces)
		{
			foreach (R3D_RainSurface s : m_aSurfaces)
			{
				if (s.m_Entity)
					SCR_EntityHelper.DeleteEntityAndChildren(s.m_Entity);
				s.m_Entity = null;
				s.m_Material = null;
				s.m_Layer = null;
			}
		}
		if (m_aWipers)
		{
			foreach (R3D_WindshieldWiper w : m_aWipers)
			{
				if (w.m_Entity)
					SCR_EntityHelper.DeleteEntityAndChildren(w.m_Entity);
				w.m_Entity = null;
			}
		}
		m_bBuilt = false;
		m_bWipersBuilt = false;
	}

	//------------------------------------------------------------------------------------------------
	//! v turned by deg degrees about the unit axis (Rodrigues)
	static vector RotateAbout(vector v, vector axis, float deg)
	{
		float a = deg * Math.DEG2RAD;
		float c = Math.Cos(a);
		float s = Math.Sin(a);
		return v * c + (axis * v) * s + axis * (vector.Dot(axis, v) * (1 - c));
	}

	//------------------------------------------------------------------------------------------------
	protected IEntity SpawnLayer(IEntity owner, ResourceName mesh, ResourceName material, string slot, string bone)
	{
		Resource prefab = Resource.Load(m_sLayerPrefab);
		Resource meshRes = Resource.Load(mesh);
		if (!prefab || !prefab.IsValid() || !meshRes || !meshRes.IsValid())
		{
			Print(string.Format("R3D_WindshieldRainComponent: cannot load %1 or %2", m_sLayerPrefab, mesh), LogLevel.WARNING);
			return null;
		}
		EntitySpawnParams sp = new EntitySpawnParams();
		sp.TransformMode = ETransformMode.WORLD;
		owner.GetWorldTransform(sp.Transform);
		IEntity e = GetGame().SpawnEntityPrefabLocal(prefab, owner.GetWorld(), sp);
		if (!e)
			return null;
		string remap;
		if (!material.IsEmpty())
			remap = string.Format("$remap '%1' '%2';", slot, material);
		e.SetObject(meshRes.GetResource().ToVObject(), remap);
		// a prefab spawned without a mesh does not carry the VISIBLE flag: set it, or the new mesh never draws
		e.SetFlags(EntityFlags.VISIBLE, false);
		TNodeId pivot = -1;
		if (!bone.IsEmpty() && owner.GetAnimation())
			pivot = owner.GetAnimation().GetBoneIndex(bone);
		// AUTO_TRANSFORM: follow the parent (or bone); without it the layer stays at the world origin
		owner.AddChild(e, pivot, EAddChildFlags.AUTO_TRANSFORM);
		vector mat[4];
		Math3D.MatrixIdentity4(mat);
		if (bone.IsEmpty())
			mat[3] = m_vMeshOffset;
		e.SetLocalTransform(mat);
		e.Update();
		return e;
	}

	//------------------------------------------------------------------------------------------------
	protected void Build(IEntity owner)
	{
		m_bBuilt = true;
		if (m_aSurfaces)
		{
			foreach (R3D_RainSurface s : m_aSurfaces)
			{
				s.m_Entity = SpawnLayer(owner, s.m_sMesh, s.m_sMaterial, s.m_sMaterialSlot, s.m_sBone);
				if (!s.m_Entity)
					continue;
				s.m_Material = ParametricMaterialInstanceComponent.Cast(s.m_Entity.FindComponent(ParametricMaterialInstanceComponent));
				s.m_Layer = R3D_RainLayerComponent.Cast(s.m_Entity.FindComponent(R3D_RainLayerComponent));
				s.m_iBias = -1;
				s.m_bShown = true;
				// random start offset so two streak layers never line up (beads keep the pane's own UVs)
				if (s.m_Layer && s.m_eLayer != R3D_ERainLayer.BEADS)
					s.m_Layer.m_fShiftU = Math.RandomFloat01();
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void BuildWipers(IEntity owner)
	{
		m_bWipersBuilt = true;
		if (m_aWipers)
		{
			foreach (R3D_WindshieldWiper w : m_aWipers)
			{
				if (!w.m_sBone.IsEmpty() && owner.GetAnimation())
					w.m_iBone = owner.GetAnimation().GetBoneIndex(w.m_sBone);
				if (w.m_iBone != -1)
				{
					// the hinge axis in the bone's rest frame (model-space rows)
					vector bm[4];
					owner.GetAnimation().GetBoneMatrix(w.m_iBone, bm);
					vector a = w.m_vAxis.Normalized();
					w.m_vBoneAxis = Vector(vector.Dot(a, bm[0].Normalized()), vector.Dot(a, bm[1].Normalized()), vector.Dot(a, bm[2].Normalized()));
					for (int k = 0; k < 3; k++)
						w.m_vBoneRest[k] = bm[k].Normalized();
					w.m_fBoneParkDeg = ParkOffset(w);
				}
				else if (!w.m_sMesh.IsEmpty())
				{
					w.m_Entity = SpawnLayer(owner, w.m_sMesh, ResourceName.Empty, string.Empty, string.Empty);
				}
				PlaceWiper(w);
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Signed turn about the hinge (RotateAbout's sense) taking the modelled arm's rest direction to the park direction
	protected float ParkOffset(R3D_WindshieldWiper w)
	{
		if (w.m_vBoneArmDir == vector.Zero)
			return 0;
		vector a = w.m_vAxis.Normalized();
		vector from = w.m_vBoneArmDir - a * vector.Dot(w.m_vBoneArmDir, a);
		vector to = w.m_vParkDir - a * vector.Dot(w.m_vParkDir, a);
		if (from.Length() < 0.001 || to.Length() < 0.001)
			return 0;
		from.Normalize();
		to.Normalize();
		float deg = Math.Acos(Math.Clamp(vector.Dot(from, to), -1, 1)) * Math.RAD2DEG;
		// pick the sense that lands on the park direction
		if (vector.Dot(RotateAbout(from, a, -deg), to) > vector.Dot(RotateAbout(from, a, deg), to))
			deg = -deg;
		return deg;
	}

	//------------------------------------------------------------------------------------------------
	protected void PlaceWiper(R3D_WindshieldWiper w)
	{
		float deg = w.m_fStroke * w.m_fSweep * w.m_fSign;
		if (w.m_iBone != -1)
		{
			if (!GetOwner().GetAnimation())
				return;
			deg += w.m_fBoneParkDeg;
			// turn the model's own arm about its hinge (bone-space delta, identity = rest)
			vector bmat[4];
			bmat[0] = RotateAbout("1 0 0", w.m_vBoneAxis, deg);
			bmat[1] = RotateAbout("0 1 0", w.m_vBoneAxis, deg);
			bmat[2] = RotateAbout("0 0 1", w.m_vBoneAxis, deg);
			bmat[3] = vector.Zero;
			GetOwner().GetAnimation().SetBoneMatrix(GetOwner(), w.m_iBone, bmat);
			return;
		}
		if (!w.m_Entity)
			return;
		vector mat[4];
		mat[0] = RotateAbout("1 0 0", w.m_vAxis, deg);
		mat[1] = RotateAbout("0 1 0", w.m_vAxis, deg);
		mat[2] = RotateAbout("0 0 1", w.m_vAxis, deg);
		mat[3] = w.m_vPivot;
		w.m_Entity.SetLocalTransform(mat);
		w.m_Entity.Update();
	}

	//------------------------------------------------------------------------------------------------
	protected int GetMode()
	{
		if (!m_Signals)
			return 0;
		if (m_iModeSignal == -1)
			m_iModeSignal = m_Signals.FindSignal(m_sModeSignal);
		if (m_iModeSignal == -1)
			return 0;
		return Math.Round(m_Signals.GetSignalValue(m_iModeSignal));
	}

	//------------------------------------------------------------------------------------------------
	protected float ReadRain(IEntity owner)
	{
		if (m_fForcedRain >= 0)
			return m_fForcedRain;
		ChimeraWorld world = ChimeraWorld.CastFrom(owner.GetWorld());
		if (!world)
			return 0;
		TimeAndWeatherManagerEntity weather = world.GetTimeAndWeatherManager();
		if (!weather)
			return 0;
		return Math.Clamp(weather.GetRainIntensity(), 0, 1);
	}

	//------------------------------------------------------------------------------------------------
	//! Forward airspeed (m/s, along the aircraft's nose), 0 when not moving
	protected float ForwardAirspeed(IEntity owner)
	{
		if (m_fForcedSpeed >= 0)
			return m_fForcedSpeed;
		if (!owner.GetPhysics())
			return 0;
		vector v;
		if (m_Sim)
			v = m_Sim.GetTrueAirVelocity(owner.GetOrigin());
		else
			v = owner.GetPhysics().GetVelocity();
		vector mat[4];
		owner.GetWorldTransform(mat);
		return Math.Max(0, vector.Dot(v, mat[2]));
	}

	//------------------------------------------------------------------------------------------------
	protected void UpdateWipers(float dt)
	{
		if (!m_aWipers || m_aWipers.IsEmpty())
			return;
		int mode = GetMode();
		float cycle = m_fSlowCycle;
		if (mode >= 2)
			cycle = m_fFastCycle;
		foreach (R3D_WindshieldWiper w : m_aWipers)
		{
			w.m_fPrevStroke = w.m_fStroke;
			w.m_fSweptMin = w.m_fStroke;
			w.m_fSweptMax = w.m_fStroke;
			if (mode > 0)
				w.m_bRunning = true;
			if (!w.m_bRunning)
				continue;
			float phase = w.m_fPhase + dt / Math.Max(0.2, cycle);
			if (phase >= 1)
			{
				// a cycle ended in park: stop there when switched off
				if (mode == 0)
				{
					w.m_bRunning = false;
					w.m_fPhase = 0;
					w.m_fStroke = 0;
					w.m_fSweptMin = 0;	// the last bit of the return to park still wipes
					PlaceWiper(w);
					continue;
				}
				phase -= Math.Floor(phase);
				w.m_fSweptMin = 0;	// went through park into the next cycle
			}
			// the blade turned at the end of its stroke this frame
			if (StrokeProgress(w, w.m_fPhase) < 0.5 && StrokeProgress(w, phase) >= 0.5)
				w.m_fSweptMax = 1;
			w.m_fPhase = phase;
			// rest a moment in park, then out and back with eased ends (the motor's crank)
			float p = StrokeProgress(w, phase);
			w.m_fStroke = (1 - Math.Cos(p * Math.PI2)) * 0.5;
			w.m_fSweptMin = Math.Min(w.m_fSweptMin, w.m_fStroke);
			w.m_fSweptMax = Math.Max(w.m_fSweptMax, w.m_fStroke);
			PlaceWiper(w);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! 0..1 through the out-and-back stroke for a cycle phase (0 while resting in park)
	protected static float StrokeProgress(R3D_WindshieldWiper w, float phase)
	{
		return Math.Clamp((phase - w.m_fPhaseOffset) / Math.Max(0.01, 1 - w.m_fPhaseOffset), 0, 1);
	}

	//------------------------------------------------------------------------------------------------
	//! True when the blade went over the middle of [from, to] this frame (range includes turns and park)
	protected static bool Crossed(R3D_WindshieldWiper w, float from, float to)
	{
		float mid = (from + to) * 0.5;
		return w.m_fSweptMax > w.m_fSweptMin && mid >= w.m_fSweptMin && mid <= w.m_fSweptMax;
	}

	//------------------------------------------------------------------------------------------------
	//! Position of the camera the player sees through (camera manager first, world camera as fallback)
	protected vector CameraPos(IEntity owner)
	{
		CameraManager cm = GetGame().GetCameraManager();
		if (cm)
		{
			CameraBase c = cm.CurrentCamera();
			if (c)
				return c.GetOrigin();
		}
		vector cam[4];
		owner.GetWorld().GetCurrentCamera(cam);
		return cam[3];
	}

	//------------------------------------------------------------------------------------------------
	//! The wreck model has broken glass and no wiper bones (no animation at all): rain and wipers end with the aircraft
	protected bool CheckWrecked(IEntity owner)
	{
		if (m_bWrecked)
			return true;
		if (!m_DamageManager)
			m_DamageManager = SCR_DamageManagerComponent.GetDamageManager(owner);
		if (!m_DamageManager || m_DamageManager.GetState() != EDamageState.DESTROYED)
			return false;

		m_bWrecked = true;
		ShowAll(false);
		if (m_aWipers)
		{
			foreach (R3D_WindshieldWiper w : m_aWipers)
			{
				if (w.m_Entity)
					w.m_Entity.ClearFlags(EntityFlags.VISIBLE, false);
			}
		}
		return true;
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		if (timeSlice <= 0 || CheckWrecked(owner))
			return;

		// rain level, smoothed, read a few times a second
		m_fRainTimer -= timeSlice;
		if (m_fRainTimer <= 0)
		{
			m_fRainTimer = 0.25;
			float target = ReadRain(owner);
			m_fRain += (target - m_fRain) * Math.Min(1, 0.25 / 3.0);
			if (Math.AbsFloat(target - m_fRain) < 0.01)
				m_fRain = target;
		}

		UpdateWipers(timeSlice);

		// only near the camera
		bool near = vector.DistanceSq(CameraPos(owner), owner.GetOrigin()) < m_fDrawDistance * m_fDrawDistance;
		bool anyWet = m_fRain > 0.001 || HasWet();
		// spawn after a short delay once near (the aircraft's skeleton and signals are up by then)
		if (near && (!m_bWipersBuilt || (anyWet && !m_bBuilt)))
		{
			m_fBuildTimer -= timeSlice;
			if (m_fBuildTimer <= 0)
			{
				m_fBuildTimer = 2;
				if (!m_bWipersBuilt)
					BuildWipers(owner);
				if (anyWet && !m_bBuilt)
					Build(owner);
			}
		}
		if (!near || !anyWet || !m_bBuilt)
		{
			if (!m_bHidden && m_bBuilt)
				ShowAll(false);
			m_bHidden = true;
			// glass still wets and dries while nobody looks (skipped when bone dry)
			if (anyWet)
				Integrate(owner, timeSlice, ForwardAirspeed(owner), false);
			else
				m_fDensity = 0;	// bone dry: the next rain starts from its own strength
			return;
		}
		m_bHidden = false;
		Integrate(owner, timeSlice, ForwardAirspeed(owner), true);
	}

	//------------------------------------------------------------------------------------------------
	protected bool HasWet()
	{
		if (!m_aSurfaces)
			return false;
		foreach (R3D_RainSurface s : m_aSurfaces)
		{
			if (s.m_fWet > 0.01)
				return true;
		}
		return false;
	}

	//------------------------------------------------------------------------------------------------
	protected void ShowAll(bool show)
	{
		if (m_aSurfaces)
		{
			foreach (R3D_RainSurface s : m_aSurfaces)
				Show(s, show);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void Show(R3D_RainSurface s, bool show)
	{
		if (!s.m_Entity || s.m_bShown == show)
			return;
		s.m_bShown = show;
		if (show)
			s.m_Entity.SetFlags(EntityFlags.VISIBLE, false);
		else
			s.m_Entity.ClearFlags(EntityFlags.VISIBLE, false);
	}

	//------------------------------------------------------------------------------------------------
	protected void Integrate(IEntity owner, float dt, float speed, bool apply)
	{
		if (!m_aSurfaces)
			return;
		// share of the drops running aft instead of sitting
		float flow = Math.Clamp((speed - m_fFlowStart) / Math.Max(0.1, m_fFlowFull - m_fFlowStart), 0, 1);
		flow = flow * flow * (3 - 2 * flow);
		float glassSpeed = Math.Min(m_fFlowMax, speed * m_fFlowSpeedFactor);
		m_fClock += dt;
		// drop count follows the rain strength: rises within seconds, falls as the glass dries
		if (m_fRain > m_fDensity)
			m_fDensity = Math.Min(m_fRain, m_fDensity + 0.3 * dt);
		else
			m_fDensity = Math.Max(m_fRain, m_fDensity - m_fDryRate * dt);
		float density = m_fLightRainDrops + (1 - m_fLightRainDrops) * m_fDensity;

		foreach (R3D_RainSurface s : m_aSurfaces)
		{
			float gain = m_fWetRate * m_fRain;
			float loss = m_fDryRate;
			if (s.m_eLayer == R3D_ERainLayer.BEADS)
				loss += m_fBlowOff * speed;
			else if (s.m_eLayer == R3D_ERainLayer.STREAK)
				gain *= 3;	// streaks are the live flow: they follow the rain quickly
			// w' = gain (1 - w) - loss w, solved exactly over dt
			float k = gain + loss;
			if (k > 0)
			{
				float eq = gain / k;
				s.m_fWet = eq + (s.m_fWet - eq) * Math.Pow(2.718281828, -k * dt);
			}

			// the wiper clears its strip as it goes over it
			if (s.m_iWiper >= 0 && m_aWipers && s.m_iWiper < m_aWipers.Count())
			{
				R3D_WindshieldWiper w = m_aWipers[s.m_iWiper];
				if (Crossed(w, s.m_fStrokeFrom, s.m_fStrokeTo))
					s.m_fWet = Math.Min(s.m_fWet, m_fWipeResidue);
			}

			if (!apply || !s.m_Entity)
				continue;

			float shown = s.m_fWet * s.m_fCoverage * density;
			float opacity = s.m_fOpacity;
			float run = 0;
			if (s.m_eLayer == R3D_ERainLayer.STREAK)
			{
				// more streaks as the speed builds (each carries its own reveal value), fading in over the first half
				shown *= flow;
				opacity *= Math.Min(1, flow * 2);
				run = glassSpeed;
			}
			else if (s.m_eLayer == R3D_ERainLayer.RUNOFF)
			{
				opacity *= 1 - flow;
				run = m_fRunoffSpeed;
			}
			if (s.m_fCycle > 0 && s.m_eLayer != R3D_ERainLayer.STREAK && m_fRain <= 0.01)
			{
				// rain stopped: no new set lands; the drops stay as they were and dry off
				shown *= s.m_fCycleShown;
				opacity *= s.m_fCycleOpacity;
			}
			else if (s.m_fCycle > 0 && s.m_eLayer != R3D_ERainLayer.STREAK)
			{
				float c = m_fClock / s.m_fCycle + s.m_fCyclePhase;
				int n = Math.Floor(c);
				float life = c - n;
				if (n != s.m_iCycle && s.m_Layer)
				{
					// a new set: move the pattern (same for every strip of this phase, so strips still line up)
					s.m_iCycle = n;
					float u = n * 0.6180339 + s.m_fCyclePhase * 0.37;
					s.m_Layer.m_fShiftU = u - Math.Floor(u);
					if (s.m_eLayer == R3D_ERainLayer.BEADS)
					{
						float v = n * 0.4142136 + s.m_fCyclePhase * 0.71;
						s.m_Layer.m_fShiftV = v - Math.Floor(v);
					}
				}
				// land one by one over the first 45 %, then fade over the last 45 %
				s.m_fCycleShown = Math.Clamp(life / 0.45, 0, 1);
				float fade = Math.Clamp((life - 0.55) / 0.45, 0, 1);
				s.m_fCycleOpacity = 1 - fade * fade * (3 - 2 * fade);
				shown *= s.m_fCycleShown;
				opacity *= s.m_fCycleOpacity;
			}
			if (run > 0 && s.m_Layer)
			{
				float shift = s.m_Layer.m_fShiftV + m_fShiftSign * run * s.m_fFlowScale * dt;
				s.m_Layer.m_fShiftV = shift - Math.Floor(shift);
			}
			if (opacity < 0.01 || shown < 0.01)
			{
				Show(s, false);
				continue;
			}
			Show(s, true);
			if (s.m_Layer)
				s.m_Layer.m_fAlphaMul = opacity;
			if (s.m_Material)
			{
				// drops carry reveal values 0.16..0.98: bias 255 hides all, 0 shows all
				int bias = Math.Clamp(Math.Round(255 * (1 - shown)), 0, 255);
				if (bias != s.m_iBias)
				{
					s.m_Material.SetUserAlphaTestParam(bias);
					s.m_iBias = bias;
				}
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	// Test and debug hooks
	//! Angle (deg) the wiper's bone is turned from rest, read back from the animated pose; -1 without a bone
	//! Axis (model space) of the wiper bone's turn from rest, read back from the animated pose
	vector R3D_GetWiperBoneTurnAxis(int i)
	{
		if (!m_aWipers || !m_aWipers.IsIndexValid(i) || m_aWipers[i].m_iBone == -1)
			return vector.Zero;
		R3D_WindshieldWiper w = m_aWipers[i];
		vector bm[4];
		GetOwner().GetAnimation().GetBoneMatrix(w.m_iBone, bm);
		// rotation taking the rest rows to the current rows: its axis is along sum_k rest_k x cur_k
		vector ax = vector.Zero;
		for (int k = 0; k < 3; k++)
			ax = ax + w.m_vBoneRest[k] * bm[k].Normalized();
		return ax.Normalized();
	}

	float R3D_GetWiperBoneAngle(int i)
	{
		if (!m_aWipers || !m_aWipers.IsIndexValid(i) || m_aWipers[i].m_iBone == -1)
			return -1;
		R3D_WindshieldWiper w = m_aWipers[i];
		vector bm[4];
		GetOwner().GetAnimation().GetBoneMatrix(w.m_iBone, bm);
		float tr = 0;
		for (int k = 0; k < 3; k++)
			tr += vector.Dot(w.m_vBoneRest[k], bm[k].Normalized());
		return Math.Acos(Math.Clamp((tr - 1) * 0.5, -1, 1)) * Math.RAD2DEG;
	}

	void R3D_SetForcedRain(float rain)
	{
		m_fForcedRain = rain;
		if (rain >= 0)
			m_fRain = rain;
	}

	void R3D_SetForcedSpeed(float speed)
	{
		m_fForcedSpeed = speed;
	}

	void R3D_SetWetAll(float wet)
	{
		if (!m_aSurfaces)
			return;
		foreach (R3D_RainSurface s : m_aSurfaces)
			s.m_fWet = wet;
	}

	string R3D_Describe()
	{
		string txt = string.Format("rain %1, built %2, hidden %3, mode %4", m_fRain.ToString(-1, 2), m_bBuilt, m_bHidden, GetMode());
		if (m_aWipers)
		{
			foreach (int i, R3D_WindshieldWiper w : m_aWipers)
				txt += string.Format(" | wiper %1 running %2 phase %3 stroke %4 sign %5 ent %6", i, w.m_bRunning, w.m_fPhase.ToString(-1, 2), w.m_fStroke.ToString(-1, 2), w.m_fSign, w.m_Entity != null || w.m_iBone != -1);
		}
		return txt;
	}

	string R3D_DescribeSurfaces()
	{
		string txt;
		if (!m_aSurfaces)
			return txt;
		foreach (int i, R3D_RainSurface s : m_aSurfaces)
		{
			string shift;
			if (s.m_Layer)
				shift = s.m_Layer.m_fShiftV.ToString(-1, 2) + " a" + s.m_Layer.m_fAlphaMul.ToString(-1, 2);
			bool flag = s.m_Entity && (s.m_Entity.GetFlags() & EntityFlags.VISIBLE) != 0;
			bool obj = s.m_Entity && s.m_Entity.GetVObject() != null;
			txt += string.Format("[%1 w%2 b%3 v%4 f%5 o%6 %7] ", i, s.m_fWet.ToString(-1, 2), s.m_iBias, s.m_bShown, flag, obj, shift);
			if (i == 0 && s.m_Entity)
			{
				vector mins, maxs;
				s.m_Entity.GetWorldBounds(mins, maxs);
				txt += string.Format("(origin %1 local %2 bounds %3 %4 parent %5) ", s.m_Entity.GetOrigin(), GetOwner().CoordToLocal(s.m_Entity.GetOrigin()), mins, maxs, s.m_Entity.GetParent() == GetOwner());
			}
		}
		return txt;
	}

	array<ref R3D_RainSurface> R3D_GetSurfaces()
	{
		return m_aSurfaces;
	}

	array<ref R3D_WindshieldWiper> R3D_GetWipers()
	{
		return m_aWipers;
	}
}
