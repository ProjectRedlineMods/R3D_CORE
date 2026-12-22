[BaseContainerProps()]
class ADM_WingSection 
{
	[Attribute("1", UIWidgets.EditBox, "Length of wing section in meters")]
	float m_Span;
	
	[Attribute("1", UIWidgets.EditBox, "Width of wing in meters")]
	float m_Chord;
	
	[Attribute(defvalue: "0.25", params: "0 1 0.05", uiwidget: UIWidgets.Slider, desc: "Position of aerodynamic center line in terms of x/c")]
	float m_ACPosition;
	
	[Attribute("0", UIWidgets.EditBox, "Angle of twist relative to body in degrees: the section meets the air at its body angle of attack minus this (negative = leading edge up, more lift; positive = leading edge down)")]
	float m_TwistAngle;
	
	[Attribute("0", UIWidgets.EditBox, "Angle of sweep relative to body in degrees")]
	float m_SweepAngle;
	
	[Attribute("0", UIWidgets.EditBox, "Angle of wing relative to horizontal in degrees. (Make negative for anhedral)")]
	float m_DihedralAngle;
	
	[Attribute("0", UIWidgets.EditBox, "Engine (ADM_EngineComponent m_EngIndex) whose propeller slipstream flows over this section, 0: none. The lift and drag of the blown part go with the slipstream's dynamic pressure")]
	int m_iSlipstreamEngine;
	
	[Attribute("0", UIWidgets.EditBox, "Share of this section's span inside that slipstream, 0..1 (the propeller diameter over the section's span, where the disc is wholly in front of it)")]
	float m_fSlipstreamShare;
	
	[Attribute(uiwidget: UIWidgets.CurveDialog, params: "180 10 -90 -5")]
	ref Curve m_vLiftCurve;
	
	[Attribute(uiwidget: UIWidgets.CurveDialog, params: "180 4 -90 -2")]
	ref Curve m_vDragCurve;
	
	[Attribute(UIWidgets.Object)]
	ref array<ref ADM_ControlSurface> m_ControlSurfaces;
	
	vector m_vNormal; // relative to body frame
	vector m_vSpan; // relative to body frame
	vector m_vChord; // relative to body frame
	// what the section's own angle of attack is measured against: across the aircraft's forward axis and the section's
	// span (twist is added as incidence, sweep has no part in it). Up for a level section, sideways for a fin; the lift
	// direction (flow x span) is along it for a positive angle
	vector m_vFlowNormal;
	bool m_bFlowNormal;	// false: the span runs along the aircraft, there is none
	vector m_vAerodynamicCenter; // relative to body frame
	float m_fSurfaceArea;
	
	// Stall angles of attack: where the lift curve peaks, above and below zero (degrees)
	float m_fStallAoA = 15;
	float m_fStallAoANeg = -15;
	protected bool m_bStallFound;
	// stall lag (ADM_FixedWingSimulation m_fStallLag): how far the flow over this section has come away, 0 attached, 1 separated
	float m_fSeparation;

	//! Static separation at aoa: 0 inside the stall angles, growing to 1 over the 5 deg past them
	protected float StaticSeparation(float aoa)
	{
		return Math.Clamp(Math.Max(aoa - m_fStallAoA, m_fStallAoANeg - aoa) / 5, 0, 1);
	}

	//! Moves the separation towards its static value at aoa: lag chord lengths of travel to come away, twice that to
	//! reattach. Every machine, each step (also where the forces are not worked out), so a new owner carries on from it
	void UpdateSeparation(float aoa, float speed, float dt, float lag)
	{
		if (lag <= 0 || dt <= 0)
			return;
		FindStallAngles();
		float fs = StaticSeparation(aoa);
		float tau = lag * Math.Max(Math.AbsFloat(m_Chord), 0.5) / Math.Max(speed, 5);
		if (fs < m_fSeparation)
			tau *= 2;
		float x = dt / tau;
		float k = x - x * x / 2;
		if (x > 0.01)
			k = 1 - Math.Pow(2.718281828, -x);
		m_fSeparation += (fs - m_fSeparation) * k;
	}

	//! Lift with the flow fully attached: the curve inside the stall angles, past them the stall value growing with the
	//! angle (up to 15% more)
	protected float AttachedLift(float aoa)
	{
		if (aoa > m_fStallAoA && m_fStallAoA > 0)
			return LegacyCurve.Curve(ECurveType.CurveProperty2D, m_fStallAoA, m_vLiftCurve)[1] * Math.Min(aoa / m_fStallAoA, 1.15);
		if (aoa < m_fStallAoANeg && m_fStallAoANeg < 0)
			return LegacyCurve.Curve(ECurveType.CurveProperty2D, m_fStallAoANeg, m_vLiftCurve)[1] * Math.Min(aoa / m_fStallAoANeg, 1.15);
		return LegacyCurve.Curve(ECurveType.CurveProperty2D, aoa, m_vLiftCurve)[1];
	}

	//! Lift with the flow fully separated: chosen so that attached and separated, blended by the static separation, give
	//! the curve itself (past the 5 deg ramp: the curve); inside the stall angles the curve scaled by the ratio it has
	//! 1 deg past the stall, so lift is continuous at the stall angle
	protected float SeparatedLift(float aoa)
	{
		float fs = StaticSeparation(aoa);
		if (fs >= 0.2)
			return (LegacyCurve.Curve(ECurveType.CurveProperty2D, aoa, m_vLiftCurve)[1] - AttachedLift(aoa) * (1 - fs)) / fs;
		// the ratio at 1 deg past the nearer stall angle (fs 0.2), applied to the curve here
		float edge = m_fStallAoA + 1;
		if (aoa < 0)
			edge = m_fStallAoANeg - 1;
		float atEdge = LegacyCurve.Curve(ECurveType.CurveProperty2D, edge, m_vLiftCurve)[1];
		float sepEdge = (atEdge - AttachedLift(edge) * 0.8) / 0.2;
		float ratio = 0.6;
		if (Math.AbsFloat(atEdge) > 0.01)
			ratio = Math.Clamp(sepEdge / atEdge, 0.3, 1);
		float here = LegacyCurve.Curve(ECurveType.CurveProperty2D, aoa, m_vLiftCurve)[1];
		if (fs <= 0)
			return here * ratio;
		// 0 < fs < 0.2: from the inside value to the edge value
		return here * ratio + (sepEdge - atEdge * ratio) * (fs / 0.2);
	}

	//! Section lift coefficient (2D) at aoa with the lagged separation (UpdateSeparation): attached and separated lift
	//! blended by it. Equals the curve once the separation has settled. lag 0: the curve as it is
	float LiftWithLag(float aoa, float lag)
	{
		if (lag <= 0)
			return LegacyCurve.Curve(ECurveType.CurveProperty2D, aoa, m_vLiftCurve)[1];
		FindStallAngles();
		float att = AttachedLift(aoa);
		return att + (SeparatedLift(aoa) - att) * m_fSeparation;
	}

	//! Finds the stall angles from the lift curve, once: the first peak on each side. A curve that rises again past the
	//! stall (flat-plate lift near 45 deg, for deep-stall recovery) keeps its stall at the first peak: the search stops
	//! once the lift has fallen well below the best so far (10%, at least 0.05; only past CL 0.4, so a small wiggle near
	//! zero lift does not end the search).
	void FindStallAngles()
	{
		if (m_bStallFound || !m_vLiftCurve || m_vLiftCurve.IsEmpty())
			return;
		m_bStallFound = true;
		float best = -1e9;
		for (float a = 0; a <= 45; a += 0.5)
		{
			float cl = LegacyCurve.Curve(ECurveType.CurveProperty2D, a, m_vLiftCurve)[1];
			if (cl > best + 0.0001)
			{
				best = cl;
				m_fStallAoA = a;
			}
			else if (best > 0.4 && cl < best - Math.Max(0.05, best * 0.1))
				break;
		}
		best = 1e9;
		for (float b = 0; b >= -45; b -= 0.5)
		{
			float cln = LegacyCurve.Curve(ECurveType.CurveProperty2D, b, m_vLiftCurve)[1];
			if (cln < best - 0.0001)
			{
				best = cln;
				m_fStallAoANeg = b;
			}
			else if (best < -0.4 && cln > best + Math.Max(0.05, -best * 0.1))
				break;
		}
	}

	//! Degrees added to the body angle of attack to give this section's own (the sign the original ADM code used for twist)
	float GetIncidence() { return -m_TwistAngle; }

	void SetNormalVector(vector n) { m_vNormal = n; }
	void SetSpanVector(vector c)
	{
		m_vSpan = c;
		m_vFlowNormal = vector.Forward * c;
		m_bFlowNormal = m_vFlowNormal.LengthSq() > 0.0001;
		if (m_bFlowNormal)
			m_vFlowNormal.Normalize();
	}
	void SetChordVector(vector c) { m_vChord = c; }
	void SetAerodynamicCenter(vector ac) { m_vAerodynamicCenter = ac; }
	void SetSurfaceArea(float f) { m_fSurfaceArea = f; }
}