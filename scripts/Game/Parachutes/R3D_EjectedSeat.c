//! The seat model of an ejection (Arma Reforger), on every machine that draws: it goes up with the packed parachute, under
//! its occupant, and falls away when the parachute opens. Picture only: no physics, nothing replicated.
class R3D_EjectedSeat
{
	static const ResourceName MODEL_HOLDER = "{5E3C7A10C07A0500}Prefabs/R3D_Parachutes/R3D_EjectedSeat.et";
	static const float CLEAR = 25;				// m
	static const float GONE_AFTER = 20;			// s after it has fallen away

	protected static ref array<ref R3D_EjectedSeat> s_aSeats = {};

	protected IEntity m_Seat;
	protected IEntity m_Parachute;
	protected ZEL_ParachuteComponent m_Canopy;
	protected vector m_vLast;					// where the seat was a frame ago
	protected vector m_vVelocity;
	protected bool m_bFalling, m_bDown;
	protected float m_fFallen;					// s since it fell away
	protected float m_fPitch, m_fRoll;			// turning as it falls, degrees a second

	//------------------------------------------------------------------------------------------------
	//! model: a .xob, or a prefab with Hierarchy and without RplComponent and RigidBody. offset and angles: against the parachute.
	static void Show(notnull IEntity parachute, ResourceName model, vector offset, vector angles)
	{
		Resource res = Resource.Load(model);
		if (!res || !res.IsValid())
		{
			Print(string.Format("R3D_EjectedSeat: no seat model %1", model), LogLevel.WARNING);
			return;
		}
		BaseWorld world = parachute.GetWorld();
		EntitySpawnParams spawn = new EntitySpawnParams();
		spawn.TransformMode = ETransformMode.LOCAL;
		spawn.Parent = parachute;
		Math3D.AnglesToMatrix(angles, spawn.Transform);
		spawn.Transform[3] = offset;
		IEntity seat;
		string ext;
		FilePath.StripExtension(model, ext);
		if (ext == "xob")
		{
			// a bare entity cannot hang on another one: it takes the Hierarchy of this prefab
			seat = GetGame().SpawnEntityPrefabLocal(Resource.Load(MODEL_HOLDER), world, spawn);
			if (seat)
				seat.SetObject(res.GetResource().ToVObject(), "");
		}
		else
			seat = GetGame().SpawnEntityPrefabLocal(res, world, spawn);
		if (!seat)
			return;
		seat.SetFlags(EntityFlags.VISIBLE, true);

		R3D_EjectedSeat s = new R3D_EjectedSeat();
		s.m_Seat = seat;
		s.m_Parachute = parachute;
		s.m_Canopy = ZEL_ParachuteComponent.Cast(parachute.FindComponent(ZEL_ParachuteComponent));
		s.m_vLast = seat.GetOrigin();
		s.m_fPitch = Math.RandomFloat(40, 110);
		s.m_fRoll = Math.RandomFloat(-60, 60);
		// a new game has a new queue: never trust that the call is still there
		GetGame().GetCallqueue().Remove(UpdateAll);
		GetGame().GetCallqueue().CallLater(UpdateAll, 0, true);
		s_aSeats.Insert(s);
	}

	//! Every frame while there are any
	protected static void UpdateAll()
	{
		BaseWorld world = GetGame().GetWorld();
		for (int i = s_aSeats.Count() - 1; i >= 0; i--)
		{
			if (!world || !s_aSeats[i].Update(world, world.GetTimeSlice()))
				s_aSeats.Remove(i);
		}
		if (s_aSeats.IsEmpty())
			GetGame().GetCallqueue().Remove(UpdateAll);
	}

	//! False when it is gone
	protected bool Update(BaseWorld world, float dt)
	{
		// it goes with the parachute when that is removed before it opened
		if (!m_Seat)
			return false;
		if (dt <= 0)
			return true;
		if (!m_bFalling)
		{
			// smoothed: from one frame to the next the parachute moves in physics steps
			vector pos = m_Seat.GetOrigin();
			m_vVelocity = vector.Lerp(m_vVelocity, (pos - m_vLast) / dt, Math.Min(dt * 8, 1));
			m_vLast = pos;
			if (!m_Canopy || (!m_Canopy.IsOpen() && m_Canopy.IsFlying()))
				return true;
			m_bFalling = true;
			m_Parachute.RemoveChild(m_Seat, true);
			return true;
		}
		m_fFallen += dt;
		if (m_fFallen > GONE_AFTER)
		{
			SCR_EntityHelper.DeleteEntityAndChildren(m_Seat);
			return false;
		}
		if (m_bDown)
			return true;
		m_vVelocity[1] = m_vVelocity[1] - 9.81 * dt;
		// air drag: about 60 m/s at most
		m_vVelocity = m_vVelocity * Math.Max(1 - 0.0027 * m_vVelocity.Length() * dt, 0);
		vector from = m_Seat.GetOrigin();
		TraceParam trace = new TraceParam();
		trace.Start = from;
		trace.End = from + m_vVelocity * dt;
		trace.Flags = TraceFlags.WORLD | TraceFlags.OCEAN;
		// things standing about only when it is clear of its occupant, the parachute opening above it and the aircraft
		if (m_vVelocity[1] < 0 && (!m_Parachute || vector.DistanceSq(from, m_Parachute.GetOrigin()) > CLEAR * CLEAR))
			trace.Flags = trace.Flags | TraceFlags.ENTS;
		trace.Exclude = m_Seat;
		float hit = world.TraceMove(trace, null);
		vector mat[4];
		m_Seat.GetWorldTransform(mat);
		vector turn[3], turned[3];
		Math3D.AnglesToMatrix(Vector(0, m_fPitch * dt, m_fRoll * dt), turn);
		Math3D.MatrixMultiply3(mat, turn, turned);
		for (int i = 0; i < 3; i++)
			mat[i] = turned[i];
		mat[3] = from + (trace.End - from) * hit;
		m_Seat.SetWorldTransform(mat);
		m_Seat.Update();
		m_bDown = hit < 1;
		return true;
	}
}
