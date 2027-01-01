class R3D_AutopilotRouteClass : R3D_AutopilotAimClass
{
}

//! The autopilot in the air: holding a heading and height, following a route, orbiting a point
class R3D_AutopilotRoute : R3D_AutopilotAim
{
	[Attribute("6000", UIWidgets.EditBox, "Length of the straight final approach, metres from the threshold", category: "Landing")]
	protected float m_fFinalLength;

	[Attribute("0", desc: "Crosswind landing: wheel height (m) below which the flare turns the nose onto the runway heading with the rudder, so the wheels touch pointing down the runway and not across it. 0: no rudder for this (the aircraft lands with whatever crab the wind gives it). Set per aircraft: a second or so before touchdown at its flare sink rate")]
	protected float m_fDecrabHeight;

	[Attribute("0", UIWidgets.CheckBox, "Crosswind landing: hold the centreline with the crab all the way down the flare, instead of letting the track follow the nose as the wheels come down (which drifts a heavy aircraft with a long flare downwind). Use with m_fDecrabHeight", category: "Landing")]
	protected bool m_bFlareHoldLine;

	[Attribute("400", UIWidgets.EditBox, "A route point counts as reached within this distance, metres", category: "Navigation")]
	protected float m_fArriveRadius;
	[RplProp(condition: RplCondition.OwnerOnly)]
	protected float m_fHeading;			// HOLD: degrees
	[RplProp(condition: RplCondition.OwnerOnly)]
	protected bool m_bLoop;				// ROUTE: start again after the last point; otherwise orbit it
	[RplProp(condition: RplCondition.OwnerOnly)]
	protected float m_fPatrolLead;		// metres before the corner; zero on ordinary routes
	[RplProp(condition: RplCondition.OwnerOnly)]
	protected vector m_vOrbitCentre;
	[RplProp(condition: RplCondition.OwnerOnly)]
	protected float m_fOrbitRadius;
	[RplProp(condition: RplCondition.OwnerOnly)]
	protected bool m_bOrbitRight;
	[RplProp(condition: RplCondition.OwnerOnly)]
	protected bool m_bPatrolOrbit;		// GM Patrol and Loiter use the ground track
	protected float m_fRouteAskedAt;
	protected int m_iRouteAsked = -1;	// owner (client): asked the authority to move on from this waypoint
	[RplProp()]
	protected int m_iRouteSeq;			// bumped by every new route: the simulating owner forgets its waypoint state
	protected int m_iRouteSeqSeen;
	protected int m_iFinishedRoute = -1;	// authority only, set by the last point, never by a mode change

	int GetRouteSequence() { return m_iRouteSeq; }
	bool FinishedRoute(int sequence) { return m_iFinishedRoute == sequence; }
	protected bool m_bDownwind;			// ENTRY from inside the gate: flying the downwind leg out past it
	protected float m_fDownwindSide = 1;	// which side of the centreline the downwind leg is on (1 right, -1 left)
	protected bool m_bInFlare;
	protected float m_fFlareFrac;		// 1 at the flare height, 0 on the runway
	protected float m_fLineTrim;		// metres the centreline aim is moved to take out a steady drift off it
	protected int m_iTurnPoint = -1;		// route point m_fTurnedOnPoint counts for
	protected float m_fTurnedOnPoint;	// degrees turned since heading for that point
	protected bool m_bApproached;		// flew at that point from close by

	//! Authority or owner: the heading of a HOLD, degrees
	float GetHoldHeading()
	{
		return m_fHeading;
	}

	//! Fly a heading (degrees) at an altitude above sea level (metres) and speed (km/h; 0 for the cruise speed)
	override void EngageHold(float heading, float altitude, float speedKmh = 0)
	{
		if (!IsAuthority())
			return;
		ClearQueued();
		m_eMode = R3D_EAutopilotMode.HOLD;
		m_fHeading = heading;
		m_fAltitude = altitude;
		SetSpeed(speedKmh);
		Replication.BumpMe();
	}

	//! Fly through points (x, altitude above sea level, z), at a speed (km/h; 0 for the cruise speed). After the last
	//! point it starts again (loop), or orbits the last point.
	void EngageRoute(notnull array<vector> points, float speedKmh = 0, bool loop = false, float patrolLead = 0)
	{
		if (!IsAuthority() || points.IsEmpty())
			return;
		ClearQueued();
		m_eMode = R3D_EAutopilotMode.ROUTE;
		m_aRoute.Copy(points);
		m_iRouteIndex = 0;
		m_iRouteSeq++;
		m_bLoop = loop;
		m_fPatrolLead = patrolLead;
		m_bPatrolOrbit = false;
		m_fAltitude = points[0][1];
		SetSpeed(speedKmh);
		Replication.BumpMe();
	}

	//! Circle a point (its y is ignored) at a radius (metres), to the right (clockwise seen from above) or left
	void EngageOrbit(vector centre, float radius, bool right, float altitude, float speedKmh = 0, bool patrol = false)
	{
		if (!IsAuthority())
			return;
		ClearQueued();
		SetSpeed(speedKmh);
		m_eMode = R3D_EAutopilotMode.ORBIT;
		m_vOrbitCentre = centre;
		m_bPatrolOrbit = patrol;
		// Size the station circle at the requested altitude even when joining from higher up.
		float factor = EasFactor();
		if (patrol)
			factor = EasFactorAt(altitude);
		m_fOrbitRadius = Math.Max(radius, TurnRadius(m_fSpeed / factor) * 1.1);
		m_bOrbitRight = right;
		m_fAltitude = altitude;
		Replication.BumpMe();
	}

	//! Simulating owner (a client) reached waypoint index: the authority moves on (only if it is still that one)
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_NextRoutePoint(int index, int routeSeq)
	{
		// a late request from an earlier route does not move the new one on
		if (!m_ReportLimit.TakeNow() || m_eMode != R3D_EAutopilotMode.ROUTE || routeSeq != m_iRouteSeq || index != m_iRouteIndex || !m_aRoute.IsIndexValid(index))
			return;
		// near it, by the widest pass the flight code takes and three seconds of flight (it asks again after 3 s)
		float speed;
		if (GetOwner().GetPhysics())
			speed = GetOwner().GetPhysics().GetVelocity().Length();
		float reach = Math.Max(m_fArriveRadius * 2.5, TurnRadius(speed * 3.6) * 2.5);
		if (vector.DistanceXZ(GetOwner().GetOrigin(), m_aRoute[index]) < Math.Max(reach, m_fPatrolLead) + speed * 3 + 100)
			NextRoutePoint();
	}

	//! Route point being flown to
	vector SideOrbitCentre() { return m_vOrbitCentre; }
	float SideOrbitRadius() { return m_fOrbitRadius; }

	int GetRouteIndex()
	{
		return m_iRouteIndex;
	}

	//------------------------------------------------------------------------------------------------
	//! ORBIT: radius flown now, metres: wider while the aircraft is faster than commanded (it speeds up to take its
	//! flaps in), so that the turn stays within the bank limit
	protected float OrbitRadiusNow(vector vel)
	{
		// Keep the station tangent fixed. A burst of ground speed near entry
		// moved the target out under the aircraft and reversed the bank.
		// SteerBank still limits the actual turn throughout the join.
		if (m_bPatrolOrbit || m_fFlapsUpSpeed <= 0)
			return m_fOrbitRadius;
		vel[1] = 0;
		return Math.Max(m_fOrbitRadius, TurnRadius(vel.Length() * 3.6));
	}

	protected vector WantedDirection(IEntity owner, vector pos, vector vel, out float bankFF)
	{
		bankFF = 0;
		switch (m_eMode)
		{
			case R3D_EAutopilotMode.HOLD:
			{
				float h = m_fHeading * Math.DEG2RAD;
				return Vector(Math.Sin(h), 0, Math.Cos(h));
			}
			case R3D_EAutopilotMode.AIM:
			{
				// the ground track (not the nose) onto the point: the wanted heading is turned by the crab angle;
				// in the pull-out straight ahead, wings level
				vector fwdA = owner.GetTransformAxis(2);
				fwdA[1] = 0;
				vector trk = vel;
				trk[1] = 0;
				vector toPt = m_vAimPoint - pos;
				toPt[1] = 0;
				if (AimPullingLocal() || trk.LengthSq() < 400 || toPt.LengthSq() < 1 || fwdA.LengthSq() < 0.01)
					return fwdA.Normalized();
				float wantYaw = Math.Atan2(toPt[0], toPt[2]) + Math.Atan2(fwdA[0], fwdA[2]) - Math.Atan2(trk[0], trk[2]);
				return Vector(Math.Sin(wantYaw), 0, Math.Cos(wantYaw));
			}
			case R3D_EAutopilotMode.TAKEOFF:
			{
				vector tdir, tright;
				RunwayAxes(tdir, tright);
				return tdir;
			}
			case R3D_EAutopilotMode.ROUTE:
			{
				if (m_aRoute.IsEmpty())
					break;
				vector wp = m_aRoute[Math.Clamp(m_iRouteIndex, 0, m_aRoute.Count() - 1)];
				vector to = wp - pos;
				to[1] = 0;
				float dist = to.Length();
				vector flat = vel;
				flat[1] = 0;
				// heading turned while flying to this point: a full circle near it means it lies inside the turning
				// circle, where it can only be circled
				// a new route (replicated): forget the old one's waypoint state here
				if (m_iRouteSeqSeen != m_iRouteSeq)
				{
					m_iRouteSeqSeen = m_iRouteSeq;
					m_iRouteAsked = -1;
					m_iTurnPoint = -1;
				}
				if (m_iTurnPoint != m_iRouteIndex)
				{
					m_iTurnPoint = m_iRouteIndex;
					m_fTurnedOnPoint = 0;
					m_bApproached = false;
				}
				m_fTurnedOnPoint += Math.AbsFloat(m_fTurnRate) * owner.GetWorld().GetTimeSlice();
				// reached: close, passed close by after flying at it, or circled
				float radius = TurnRadius(flat.Length() * 3.6);
				float arrive = Math.Max(m_fPatrolLead, Math.Max(m_fArriveRadius, radius * 0.4));
				float passRadius = Math.Max(m_fArriveRadius * 2.5, radius);
				vector toLocal = owner.VectorToLocal(to);
				if (dist < passRadius && Math.AbsFloat(Math.Atan2(toLocal[0], toLocal[2]) * Math.RAD2DEG) < 45)
					m_bApproached = true;
				bool passed = m_bApproached && dist < passRadius && vector.Dot(flat, to) < 0;
				bool circled = m_fTurnedOnPoint > 330 && dist < radius * 2.5;
				if (dist < arrive || passed || circled)
					NextRoutePoint();
				if (m_eMode != R3D_EAutopilotMode.ROUTE)
					return WantedDirection(owner, pos, vel, bankFF);
				wp = m_aRoute[m_iRouteIndex];
				m_fAltitude = wp[1];
				to = wp - pos;
				to[1] = 0;
				return to.Normalized();
			}
			case R3D_EAutopilotMode.ORBIT:
			{
				vector radial = pos - m_vOrbitCentre;
				radial[1] = 0;
				float d = radial.Length();
				if (d < 1)
					return owner.GetTransformAxis(2);
				radial = radial / d;
				vector tangent = Vector(radial[2], 0, -radial[0]);	// up x radial: clockwise seen from above
				float side = 1;
				if (!m_bOrbitRight)
				{
					tangent = -tangent;
					side = -1;
				}
				// Steer at a point on the circle a few seconds ahead.
				if (m_bPatrolOrbit)
					vel[1] = 0;
				float v = vel.Length();
				float radius = OrbitRadiusNow(vel);
				float lead = Math.Clamp(v * 6, 200, radius * 1.5);
				float phi = lead / radius;
				if (m_bPatrolOrbit)
				{
					// Outside: aim at the tangent point on the chosen side (cos phi = R/d).
					// Inside after a resize: look along the tangent to the smaller circle.
					// The normal six-second aim takes over continuously near the ring.
					phi = Math.Max(phi, Math.Acos(Math.Min(d / radius, radius / d)));
				}
				vector carrot = m_vOrbitCentre + (radial * Math.Cos(phi) + tangent * Math.Sin(phi)) * radius;
				vector want = carrot - pos;
				want[1] = 0;
				float l1 = want.Length();
				if (l1 < 1)
					return tangent;
				// pursuit guidance: the turn that flies an arc through the carrot, lateral acceleration
				// 2 v^2 sin(eta) / L, which on the circle is exactly v^2 / r. It sets the whole bank, so the heading
				// error term is left out (the direction returned is straight ahead).
				vector wantLocal = owner.VectorToLocal(want);
				float eta = Math.Clamp(Math.Atan2(wantLocal[0], wantLocal[2]), -Math.PI_HALF, Math.PI_HALF);
				// Banking shortens the lateral component in aircraft coordinates.
				// Follow the horizontal ground track. Limit the pursuit distance on
				// a long tangent so the aircraft lines up before reaching the circle.
				if (m_bPatrolOrbit)
				{
					if (d > radius)
						l1 = Math.Min(l1, lead);
					float alongTrack = vector.Dot(vel, want);
					eta = Math.Clamp(Math.Atan2(vel[2] * want[0] - vel[0] * want[2], alongTrack), -Math.PI_HALF, Math.PI_HALF);
					// Already near the ring facing backwards: avoid circling it in reverse.
					if (alongTrack < 0 && d < 2 * radius)
						eta = side * Math.PI_HALF;
				}
				float lateral = 2 * v * v * Math.Sin(eta) / l1;
				bankFF = Math.Atan2(lateral, 9.81) * Math.RAD2DEG;
				vector ahead = owner.GetTransformAxis(2);
				ahead[1] = 0;
				return ahead.Normalized();
			}
			case R3D_EAutopilotMode.LAND:
			{
				vector rdir, rright;
				RunwayAxes(rdir, rright);
				if (m_eLandPhase == R3D_ELandPhase.GOAROUND)
					return rdir;	// straight ahead on the runway heading
				if (m_eLandPhase == R3D_ELandPhase.ENTRY)
				{
					vector gatePt = m_vRwyThreshold - rdir * m_fFinalLength;
					if (m_bDownwind)
						gatePt = m_vRwyThreshold - rdir * (m_fFinalLength + TurnRadius(vel.Length() * 3.6)) + rright * (m_fDownwindSide * 2 * TurnRadius(vel.Length() * 3.6));
					vector toGate = gatePt - pos;
					toGate[1] = 0;
					if (toGate.LengthSq() < 1)
						return rdir;
					return toGate.Normalized();
				}
				// final and flare: pursue a point on the extended centreline ahead, far enough out that the intercept
				// angle stays moderate when well off the line
				vector rel = pos - m_vRwyThreshold;
				rel[1] = 0;
				float along = vector.Dot(rel, rdir);
				float offLine = vector.Dot(rel, rright);
				float gs = vel.Length();
				float leadL = Math.Clamp(Math.Max(gs * 8, Math.AbsFloat(offLine) * 1.3), 250, 4000);
				vector aimPt = m_vRwyThreshold + rdir * (along + leadL) - rright * m_fLineTrim;
				vector toAim = aimPt - pos;
				toAim[1] = 0;
				float lAim = toAim.Length();
				if (lAim < 1)
					return rdir;
				vector aimLocal = owner.VectorToLocal(toAim);
				// the angle from the ground track (not the nose) to the aim point: in a crosswind the nose points
				// into the wind, and pursuing the point with the nose left the track drifting a steady 15 m downwind
				float trackAngle = 0;
				vector velFlat = vel;
				velFlat[1] = 0;
				if (velFlat.LengthSq() > 400)
				{
					vector velLocal = owner.VectorToLocal(velFlat);
					trackAngle = Math.Atan2(velLocal[0], velLocal[2]);
					// through the flare back to the nose, in step with the wheels coming down: touching down on the
					// track with the nose still crabbed into the wind, the wheels turned it off the runway on the rollout
					if (m_bInFlare && !m_bFlareHoldLine)
						trackAngle *= Math.Clamp(m_fFlareFrac, 0, 1);
				}
				float etaA = Math.Atan2(aimLocal[0], aimLocal[2]) - trackAngle;
				if (etaA > Math.PI)
					etaA -= Math.PI2;
				else if (etaA < -Math.PI)
					etaA += Math.PI2;
				etaA = Math.Clamp(etaA, -Math.PI_HALF, Math.PI_HALF);
				bankFF = Math.Atan2(2 * gs * gs * Math.Sin(etaA) / lAim, 9.81) * Math.RAD2DEG;
				// facing well away from the line (just past the gate, heading out): turn back at full bank
				if (Math.AbsFloat(etaA) > 45 * Math.DEG2RAD)
				{
					bankFF = m_fMaxBank;
					if (etaA < 0)
						bankFF = -m_fMaxBank;
				}
				vector fwdL = owner.GetTransformAxis(2);
				fwdL[1] = 0;
				return fwdL.Normalized();
			}
		}
		vector fwd = owner.GetTransformAxis(2);
		fwd[1] = 0;
		return fwd.Normalized();
	}

	//------------------------------------------------------------------------------------------------
	//! Authority advances the route; other simulating machines follow the replicated index
	protected void NextRoutePoint()
	{
		// the simulating owner may be a client: it asks the authority, once per waypoint
		if (!IsAuthority())
		{
			// asked again after 3 s on the same waypoint: ownership may have moved away and back meanwhile (the
			// authority ignores a request for a waypoint it has already left)
			float askNow = GetOwner().GetWorld().GetWorldTime() / 1000.0;
			if (m_iRouteAsked != m_iRouteIndex || askNow - m_fRouteAskedAt > 3)
			{
				m_iRouteAsked = m_iRouteIndex;
				m_fRouteAskedAt = askNow;
				Rpc(RpcAsk_NextRoutePoint, m_iRouteIndex, m_iRouteSeqSeen);
			}
			return;
		}
		m_iRouteIndex++;
		if (m_iRouteIndex >= m_aRoute.Count())
		{
			if (m_bLoop)
				m_iRouteIndex = 0;
			else
			{
				m_iFinishedRoute = m_iRouteSeq;
				vector last = m_aRoute[m_aRoute.Count() - 1];
				m_iRouteIndex = m_aRoute.Count() - 1;
				m_eMode = R3D_EAutopilotMode.ORBIT;
				m_vOrbitCentre = last;
				m_fOrbitRadius = Math.Max(m_fArriveRadius * 2, TurnRadius(m_fSpeed / EasFactor()) * 1.2);
				m_bOrbitRight = true;
				m_fAltitude = last[1];
			}
		}
		Replication.BumpMe();
	}
}
