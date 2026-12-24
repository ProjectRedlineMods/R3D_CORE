//! What an aircraft prefab can land with on a runway, worked out from the prefab alone (no aircraft spawned): its empty
//! mass (RigidBody Mass), the fuel it starts with (its fuel tanks' initial state), its weight settings
//! (R3D_AircraftMassComponent) and the landing settings of its R3D_AutopilotComponent. The heaviest landing weight is
//! the one whose predicted stop (the autopilot's own go-around rule: touchdown after the flare float, then brakes and
//! reverse thrust) still leaves its stop margin of runway, less a safety share, so a flight loaded to it is not sent
//! around by its own autopilot.
class R3D_AircraftLandingProfile
{
	protected static ref map<ResourceName, ref R3D_AircraftLandingProfile> s_mCache = new map<ResourceName, ref R3D_AircraftLandingProfile>();

	static const float SAFETY = 0.97;	// share of the computed heaviest landing weight a flight is loaded to

	bool m_bValid;
	float m_fEmptyKg;
	float m_fFuelKg;
	float m_fKgPerSupply = 1.25;
	float m_fMaxPayloadKg;
	float m_fPersonKg = 100;

	// autopilot landing settings (the attribute defaults where the prefab does not set them)
	protected float m_fReferenceMass;
	protected float m_fApproachSpeed = 240;
	protected float m_fTouchdownSpeedShare = 0.82;
	protected float m_fBrakeDecel = 2.8;
	protected float m_fReverseForce = 0;
	protected float m_fStopMargin = 100;
	protected float m_fFlareTime = 7.5;
	protected float m_fFlareHeight = 12;
	protected float m_fGlideSlope = 3;
	protected float m_fAimPoint = 150;
	protected float m_fFlareFloat = 40;
	protected float m_fMinAimPoint = 60;
	protected float m_fAssaultBelow = 2000;
	protected float m_fAssaultGlideSlope = 4;
	protected float m_fAssaultAimPoint = 90;
	protected float m_fAssaultFlareHeight = 9;
	protected float m_fAssaultFlareTime = 3.5;

	//------------------------------------------------------------------------------------------------
	//! The profile of an aircraft prefab (read once, then cached); null if it is not a prefab with an autopilot
	static R3D_AircraftLandingProfile Get(ResourceName prefab)
	{
		R3D_AircraftLandingProfile p;
		if (s_mCache.Find(prefab, p))
			return p;
		p = new R3D_AircraftLandingProfile();
		p.Read(prefab);
		if (!p.m_bValid)
			p = null;
		s_mCache.Set(prefab, p);
		return p;
	}

	//------------------------------------------------------------------------------------------------
	protected void Read(ResourceName prefab)
	{
		Resource res = Resource.Load(prefab);
		if (!res || !res.IsValid())
			return;
		BaseResourceObject obj = res.GetResource();
		if (!obj)
			return;
		IEntitySource src = obj.ToEntitySource();
		if (!src)
			return;
		bool hasAutopilot;
		// fuel weight is worked out after the loop: the mass component (its density) may come after the fuel manager
		float fuelLitres = 0;
		float kgPerLitre = 0.8;	// R3D_AircraftMassComponent's default
		for (int i = 0, n = src.GetComponentCount(); i < n; i++)
		{
			IEntityComponentSource comp = src.GetComponent(i);
			if (!comp)
				continue;
			string cls = comp.GetClassName();
			// an aircraft mod may derive its own autopilot or mass component: match those by inheritance, as the
			// flight's FindComponent does (the type is empty for engine classes scripts do not know)
			typename type = cls.ToType();
			if (cls == "RigidBody")
				m_fEmptyKg = GetF(comp, "Mass", 0);
			else if (cls == "R3D_AircraftMassComponent" || (type && type.IsInherited(R3D_AircraftMassComponent)))
			{
				m_fKgPerSupply = GetF(comp, "m_fKgPerSupply", 1.25);
				m_fMaxPayloadKg = GetF(comp, "m_fMaxPayload", 0);
				kgPerLitre = GetF(comp, "m_fKgPerLitre", 0.8);
				m_fPersonKg = GetF(comp, "m_fKgPerPerson", 100);
			}
			else if (cls.Contains("FuelManagerComponent"))
				fuelLitres = InitialFuelLitres(comp);
			else if (cls == "R3D_AutopilotComponent" || (type && type.IsInherited(R3D_AutopilotComponent)))
			{
				hasAutopilot = true;
				ReadAutopilot(comp);
			}
		}
		m_fFuelKg = fuelLitres * kgPerLitre;
		if (m_fReferenceMass <= 0)
			m_fReferenceMass = m_fEmptyKg;
		m_bValid = hasAutopilot && m_fEmptyKg > 0;
	}

	protected void ReadAutopilot(BaseContainer c)
	{
		m_fReferenceMass = GetF(c, "m_fReferenceMass", 0);
		m_fApproachSpeed = GetF(c, "m_fApproachSpeed", m_fApproachSpeed);
		m_fTouchdownSpeedShare = GetF(c, "m_fTouchdownSpeedShare", m_fTouchdownSpeedShare);
		m_fBrakeDecel = GetF(c, "m_fBrakeDecel", m_fBrakeDecel);
		m_fReverseForce = GetF(c, "m_fReverseForce", m_fReverseForce);
		m_fStopMargin = GetF(c, "m_fStopMargin", m_fStopMargin);
		m_fFlareTime = GetF(c, "m_fFlareTime", m_fFlareTime);
		m_fFlareHeight = GetF(c, "m_fFlareHeight", m_fFlareHeight);
		m_fGlideSlope = GetF(c, "m_fGlideSlope", m_fGlideSlope);
		m_fAimPoint = GetF(c, "m_fAimPoint", m_fAimPoint);
		m_fFlareFloat = GetF(c, "m_fFlareFloat", m_fFlareFloat);
		m_fMinAimPoint = GetF(c, "m_fMinAimPoint", m_fMinAimPoint);
		m_fAssaultBelow = GetF(c, "m_fAssaultBelow", m_fAssaultBelow);
		m_fAssaultGlideSlope = GetF(c, "m_fAssaultGlideSlope", m_fAssaultGlideSlope);
		m_fAssaultAimPoint = GetF(c, "m_fAssaultAimPoint", m_fAssaultAimPoint);
		m_fAssaultFlareHeight = GetF(c, "m_fAssaultFlareHeight", m_fAssaultFlareHeight);
		m_fAssaultFlareTime = GetF(c, "m_fAssaultFlareTime", m_fAssaultFlareTime);
	}

	protected static float GetF(BaseContainer c, string name, float def)
	{
		float v = def;
		if (c && c.Get(name, v))
			return v;
		return def;
	}

	//! Litres in all fuel tanks at spawn (each node's initial state, else full)
	protected static float InitialFuelLitres(BaseContainer fuelManager)
	{
		BaseContainerList nodes = fuelManager.GetObjectArray("FuelNodes");
		if (!nodes)
			return 0;
		float total = 0;
		for (int i = 0, n = nodes.Count(); i < n; i++)
		{
			BaseContainer node = nodes.Get(i);
			float max = GetF(node, "MaxFuel", 0);
			float initial = GetF(node, "m_fInitialFuelTankState", -1);
			if (initial < 0)
				initial = max;
			total += Math.Min(initial, max);
		}
		return total;
	}

	//------------------------------------------------------------------------------------------------
	//! Predicted stop, metres past the threshold, landing at a mass on a runway (the autopilot's PredictStop on short
	//! final at the approach speed for that mass)
	float PredictStop(float massKg, float runwayLength, float touchdown)
	{
		bool assault = m_fAssaultBelow > 0 && runwayLength < m_fAssaultBelow;
		float aim = m_fAimPoint;
		float flareH = m_fFlareHeight;
		float glide = m_fGlideSlope;
		float flareTime = m_fFlareTime;
		if (assault)
		{
			aim = m_fAssaultAimPoint;
			flareH = m_fAssaultFlareHeight;
			glide = m_fAssaultGlideSlope;
			flareTime = m_fAssaultFlareTime;
		}
		if (touchdown > 0)
			aim = Math.Max(touchdown - m_fFlareFloat, m_fMinAimPoint);
		float factor = Math.Clamp(Math.Sqrt(massKg / Math.Max(m_fReferenceMass, 1)), 0.8, 1.6);
		float v = m_fApproachSpeed * factor / 3.6;
		float flareStart = aim - flareH / Math.Max(Math.Tan(glide * Math.DEG2RAD), 0.01);
		float touch = flareStart + v * flareTime;
		float vt = v * m_fTouchdownSpeedShare;
		float decel = Math.Max(m_fBrakeDecel + m_fReverseForce / Math.Max(massKg, 1000), 0.5);
		return touch + vt * vt / (2 * decel);
	}

	//! Heaviest landing weight on a runway, kg (with the safety share); 0 if not even empty
	float MaxLandingMass(float runwayLength, float touchdown)
	{
		float limit = runwayLength - m_fStopMargin;
		float lo = m_fEmptyKg;
		if (PredictStop(lo, runwayLength, touchdown) > limit)
			return 0;
		float hi = m_fEmptyKg * 4;
		if (PredictStop(hi, runwayLength, touchdown) <= limit)
			return hi * SAFETY;
		for (int i = 0; i < 30; i++)
		{
			float mid = (lo + hi) * 0.5;
			if (PredictStop(mid, runwayLength, touchdown) <= limit)
				lo = mid;
			else
				hi = mid;
		}
		return lo * SAFETY;
	}

	//! Most supplies a flight may bring to a runway: what the landing weight leaves after the aircraft, its fuel and crew,
	//! within its maximum payload
	int MaxSupplies(float runwayLength, float touchdown, int crew = 2)
	{
		float room = MaxLandingMass(runwayLength, touchdown) - m_fEmptyKg - m_fFuelKg - crew * m_fPersonKg;
		if (m_fMaxPayloadKg > 0)
			room = Math.Min(room, m_fMaxPayloadKg - crew * m_fPersonKg);	// the crew counts as payload (R3D_AircraftMassComponent)
		if (room <= 0 || m_fKgPerSupply <= 0)
			return 0;
		return Math.Floor(room / m_fKgPerSupply);
	}

	//! Most supplies on the best landing runway of an airfield
	int MaxSuppliesAt(R3D_AirfieldData airfield, int crew = 2)
	{
		if (!airfield || !airfield.m_aRunways)
			return 0;
		int best = 0;
		foreach (R3D_AirfieldRunway r : airfield.m_aRunways)
		{
			if (r.m_bLanding)
				best = Math.Max(best, MaxSupplies(r.m_fLength, r.m_fTouchdownAlong, crew));
		}
		return best;
	}
}
