//! Arma Reforger. Follow only projectiles actually launched by this mount.
//! Reconstruct the final segment against the scene, never count a timeout as a hit.
class R3D_SideSample
{
	IEntity m_Round;
	vector m_vPrev;
	vector m_vLast;
	vector m_vAim;
	vector m_vAlong;
	vector m_vTrim;
	float m_fSeconds;
	int m_iOperator;
	int m_iEpoch;
	bool m_bCorrect;
}

class R3D_SideObservation
{
	protected ref array<ref R3D_SideSample> m_aFlying = {};
	protected R3D_SideMount m_Mount;
	protected vector m_vLastFix;
	protected vector m_vLastTrim;
	protected float m_fAge = 100;

	vector RecentTrim(vector aim, float tolerance)
	{
		if (m_fAge < 15 && vector.DistanceSq(aim, m_vLastFix) <= tolerance * tolerance)
			return m_vLastTrim;
		return vector.Zero;
	}

	void Track(R3D_SideMount mount, IEntity projectile, vector p, bool correct)
	{
		m_Mount = mount;
		R3D_SideSample sample = new R3D_SideSample();
		sample.m_iOperator = mount.m_iOperator;
		sample.m_iEpoch = mount.m_iEpoch;
		sample.m_bCorrect = correct;
		sample.m_Round = projectile;
		sample.m_vLast = p;
		sample.m_vPrev = p;
		sample.m_vAim = mount.m_vIntercept;
		sample.m_vTrim = mount.m_vTrim;
		vector along = sample.m_vAim - p;
		along[1] = 0;
		sample.m_vAlong = along.Normalized();
		m_aFlying.Insert(sample);
	}

	void Tick(BaseWorld world, float dt, bool diagnostic)
	{
		m_fAge += dt;
		for (int i = m_aFlying.Count() - 1; i >= 0; i--)
		{
			R3D_SideSample sample = m_aFlying[i];
			sample.m_fSeconds += dt;
			if (sample.m_Round && sample.m_fSeconds < 10)
			{
				vector pos = sample.m_Round.GetOrigin();
				if (vector.DistanceSq(pos, sample.m_vLast) > 0.01)
				{
					sample.m_vPrev = sample.m_vLast;
					sample.m_vLast = pos;
				}
				continue;
			}
			if (!sample.m_Round)
				Finish(world, sample, diagnostic);
			m_aFlying.Remove(i);
		}
	}

	protected void Finish(BaseWorld world, R3D_SideSample sample, bool diagnostic)
	{
		TraceParam trace = new TraceParam();
		trace.Flags = TraceFlags.WORLD | TraceFlags.ENTS | TraceFlags.OCEAN;
		trace.LayerMask = EPhysicsLayerPresets.Projectile;
		trace.Start = sample.m_vPrev;
		trace.End = sample.m_vLast + (sample.m_vLast - sample.m_vPrev) * 2;
		float t = world.TraceMove(trace, null);
		if (t >= 1)
			return;
		vector hit = trace.Start + (trace.End - trace.Start) * t;
		vector miss = hit - sample.m_vAim;
		vector along = sample.m_vAlong;
		vector right = Vector(along[2], 0, -along[0]);
		float a = vector.Dot(miss, along);
		float b = vector.Dot(miss, right);
		if (diagnostic)
			PrintFormat("R3DSIDE IMPACT slot=%1 along=%2 across=%3 x=%4 y=%5 z=%6 operator=%7", m_Mount.m_Config.m_sSlot, a, b, hit[0], hit[1], hit[2], sample.m_iOperator);
		// A late arrival from an earlier owner must not steer a new lock.
		if (!sample.m_bCorrect || sample.m_iEpoch != m_Mount.m_iEpoch)
			return;
		// Ignore premature contacts. Fuse independent estimates of the required
		// trim, not repeated increments from a burst already in flight.
		float limit = m_Mount.m_Config.m_fMaxRange * 0.04;
		if (miss.Length() > limit || Math.AbsFloat(miss[1]) > 6)
			return;
		vector estimate = sample.m_vTrim - Vector(a, b, 0);
		if (estimate.Length() > limit)
			estimate = estimate.Normalized() * limit;
		float gain = Math.Clamp(1.5 / m_Mount.m_Config.m_iBurst, 0.18, 0.75);
		m_Mount.m_vTrim += (estimate - m_Mount.m_vTrim) * gain;
		m_vLastFix = sample.m_vAim;
		m_vLastTrim = m_Mount.m_vTrim;
		m_fAge = 0;
	}
}
