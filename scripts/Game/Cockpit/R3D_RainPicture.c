//! What a weather radar shows at one range (Arma Reforger). The game has one amount of rain for the whole map: that amount sets how
//! strong the returns are and how much of the area they cover. Where they lie comes from a fixed pattern over the world that the
//! wind moves, so it is the same on every player's machine. Rays are kept by compass direction, and each is worked out again
//! only when the antenna passes over it, which keeps it cheap.
class R3D_RainPicture
{
	static const float LEAST = 0.5;				// mm an hour from which anything shows

	protected static const int RAYS = 180;		// all round, 2 degrees each
	protected static const int GATES = 48;		// steps from the aircraft to full range
	protected static const int NEW_RAYS = 3;	// worked out ahead of the antenna in one go, e.g. after another range was chosen
	protected static const int MOST_PASSED = 12;	// by the antenna in one go
	protected static const float REBUILD = 0.2;	// seconds between pictures
	protected static const float PEAK = 4;		// the strongest return, times the game's rain
	protected static const int SHADOW = 6;		// colour behind rain so heavy that nothing comes back
	protected static const float SHADOW_AFTER = 9000;	// metres of the strongest rain in a row to get there; the next weaker counts a third
	protected static const float SHADOW_LENGTH = 25000;	// metres, then returns show again so that far ranges stay readable

	protected static const int CELLS = 1024;
	protected static const int NEXT_X = 37;		// from one place in the pattern to the next one east
	protected static const int NEXT_Z = 101;	// and north
	protected static ref array<float> s_aPattern;

	protected static ref array<float> s_aSizes = {48000, 16000, 5300, 1800, 700};	// metres
	protected static ref array<float> s_aShares = {0.3, 0.35, 0.25, 0.1, 0.05};
	protected static ref array<float> s_aFrom = {0.5, 1.5, 4, 12, 50};				// mm an hour for each colour
	protected static ref array<int> s_aColors = {0xFF00601C, 0xFF00B030, 0xFFE0D000, 0xFFE01010, 0xFFE010D0, 0xFF1030C0};

	protected static const float NEVER = -1000000;

	float m_fRange;
	protected ref array<int> m_aLevels = {};	// RAYS * GATES, 0 for nothing, else colour + 1
	protected ref array<float> m_aSeen = {};	// when each ray was worked out, s; NEVER for not yet
	protected ref array<ref TriMeshDrawCommand> m_aMeshes = {};
	protected float m_fDrawn = -100;			// when it was last asked for, s
	protected float m_fBuilt = -100;
	protected float m_fBuiltHeading;
	protected int m_iSpare;
	protected float m_fAntenna;					// compass direction the antenna had, degrees
	protected ref array<float> m_aLimits = {};	// pattern value from which each colour shows

	void R3D_RainPicture(float range)
	{
		m_fRange = range;
		m_aLevels.Resize(RAYS * GATES);
		m_aSeen.Resize(RAYS);
		Forget();
		foreach (int color : s_aColors)
		{
			TriMeshDrawCommand mesh = new TriMeshDrawCommand();
			mesh.m_iColor = color;
			mesh.m_Vertices = {};
			mesh.m_Indices = {};
			m_aMeshes.Insert(mesh);
		}
		if (s_aPattern)
			return;
		s_aPattern = {};
		int seed = 12345;
		for (int i = 0; i < CELLS; i++)
		{
			seed = (seed * 75 + 74) % 65537;
			s_aPattern.Insert(seed / 65536.0);
		}
		for (int again = 0; again <= NEXT_X + NEXT_Z; again++)
			s_aPattern.Insert(s_aPattern[again]);
	}

	//! Adds the returns to a picture. rain: mm an hour, at: the aircraft less the way the pattern has drifted, heading and antenna:
	//! compass degrees, side: of the search area, scanTime: once across it, x, y, reach: of the fan in pixels
	void Draw(notnull array<ref CanvasWidgetCommand> commands, float now, float rain, vector at, float heading, float antenna, float side, float scanTime, float x, float y, float reach)
	{
		if (rain < LEAST)
		{
			if (m_fBuilt != NEVER)
				Forget();
			return;
		}
		if (now != m_fDrawn)	// the other screens with this range get the same
		{
			if (now - m_fDrawn > 1 || now < m_fDrawn)
			{
				Forget();
				m_fAntenna = antenna;
			}
			m_fDrawn = now;
			Look(rain, at, heading, antenna, side, now - scanTime * 2.5 - 1);
			float turned = Math.Repeat(heading - m_fBuiltHeading + 180, 360) - 180;
			if (now - m_fBuilt >= REBUILD || now < m_fBuilt || Math.AbsFloat(turned) > 0.3)
			{
				m_fBuiltHeading = heading;
				m_fBuilt = now;
				Build(heading, side, x, y, reach);
			}
		}
		foreach (TriMeshDrawCommand mesh : m_aMeshes)
		{
			if (!mesh.m_Indices.IsEmpty())
				commands.Insert(mesh);
		}
	}

	protected void Forget()
	{
		for (int i = 0; i < RAYS; i++)
			m_aSeen[i] = NEVER;
		m_fBuilt = NEVER;
	}

	//------------------------------------------------------------------------------------------------
	//! The rays the antenna has passed since last time, and a few of those not seen since old
	protected void Look(float rain, vector at, float heading, float antenna, float side, float old)
	{
		SetLimits(rain);
		array<float> sizes = {};
		array<float> shares = {};
		float gate = m_fRange / GATES;
		float all = 0;
		foreach (int i, float size : s_aSizes)
		{
			if (size < gate * 1.5)
				continue;	// too fine for this range
			sizes.Insert(size);
			shares.Insert(s_aShares[i]);
			all += s_aShares[i] * s_aShares[i];
		}
		if (sizes.IsEmpty())
		{
			sizes.Insert(gate * 2);
			shares.Insert(1);
			all = 1;
		}
		// as uneven with few sizes as with all of them
		float scale = 0.534 / Math.Sqrt(all);
		for (int s = 0; s < shares.Count(); s++)
			shares[s] = shares[s] * scale;

		float width = 360.0 / RAYS;
		float turned = Math.Repeat(antenna - m_fAntenna + 180, 360) - 180;
		int passed = Math.Floor(Math.AbsFloat(turned) / width);
		float way = width;
		if (turned < 0)
			way = -width;
		if (passed > MOST_PASSED)
		{
			m_fAntenna = antenna - way * MOST_PASSED;
			passed = MOST_PASSED;
		}
		for (int p = 0; p < passed; p++)
		{
			m_fAntenna += way;
			LookAlong(RayAt(m_fAntenna), at, sizes, shares);
		}

		int left = Math.Max(NEW_RAYS - passed, 1);
		int first = Math.Floor((heading - side) / width);
		int count = Math.Min(Math.Ceil((heading + side) / width) - first, RAYS);	// all with a part in the search area
		for (int tried = 0; tried < count && left > 0; tried++)
		{
			m_iSpare = (m_iSpare + 1) % count;	// goes on where it stopped, so that every ray gets its turn
			int ray = (first + m_iSpare) % RAYS;
			if (ray < 0)
				ray += RAYS;
			if (m_aSeen[ray] > old)
				continue;
			LookAlong(ray, at, sizes, shares);
			left--;
		}
	}

	protected static int RayAt(float direction)
	{
		int ray = Math.Floor(Math.Repeat(direction, 360) * RAYS / 360);
		return ray % RAYS;
	}

	//! The return goes with the third power of the pattern, so strong rain is small and lies inside weaker rain
	protected void SetLimits(float rain)
	{
		m_aLimits.Clear();
		foreach (float from : s_aFrom)
		{
			float part = from / (PEAK * rain);
			if (part < 1)
				m_aLimits.Insert(0.36 + 0.4 * Math.Pow(part, 0.3333));
			else
				m_aLimits.Insert(100);
		}
	}

	protected void LookAlong(int ray, vector at, notnull array<float> sizes, notnull array<float> shares)
	{
		float direction = (ray + 0.5) * 360 / RAYS * Math.DEG2RAD;
		float east = Math.Sin(direction) * m_fRange / GATES;
		float north = Math.Cos(direction) * m_fRange / GATES;
		float gate = m_fRange / GATES;
		float shadow = 0;	// metres of heavy rain so far
		float dark = 0;		// metres of shadow left
		int first = ray * GATES;
		for (int g = 0; g < GATES; g++)
		{
			int level = 0;
			if (dark > 0)
			{
				level = SHADOW;
				dark -= gate;
			}
			else
			{
				float x = at[0] + east * (g + 0.5);
				float z = at[2] + north * (g + 0.5);
				float value = 0.5;
				foreach (int i, float size : sizes)
					value += (Pattern(x / size + i * 7.3, z / size + i * 3.1) - 0.5) * shares[i];
				while (level < 5 && value > m_aLimits[level])
					level++;
				if (level == 5)
					shadow += gate;
				else if (level == 4)
					shadow += gate * 0.34;
				else
					shadow = 0;
				if (shadow > SHADOW_AFTER)
				{
					shadow = 0;
					dark = SHADOW_LENGTH;
				}
			}
			m_aLevels[first + g] = level;
		}
		m_aSeen[ray] = m_fDrawn;
	}

	//! 0 to 1, smooth from one whole number to the next
	protected static float Pattern(float x, float z)
	{
		int ix = Math.Floor(x);
		int iz = Math.Floor(z);
		float fx = x - ix;
		float fz = z - iz;
		fx = fx * fx * (3 - 2 * fx);
		fz = fz * fz * (3 - 2 * fz);
		int i = (ix * NEXT_X + iz * NEXT_Z) % CELLS;
		if (i < 0)
			i += CELLS;
		float south = s_aPattern[i] + (s_aPattern[i + NEXT_X] - s_aPattern[i]) * fx;
		float north = s_aPattern[i + NEXT_Z] + (s_aPattern[i + NEXT_X + NEXT_Z] - s_aPattern[i + NEXT_Z]) * fx;
		return south + (north - south) * fz;
	}

	//------------------------------------------------------------------------------------------------
	//! One mesh for each colour; steps of the same colour along a ray are one piece
	protected void Build(float heading, float side, float x, float y, float reach)
	{
		foreach (TriMeshDrawCommand mesh : m_aMeshes)
		{
			mesh.m_Vertices.Clear();
			mesh.m_Indices.Clear();
		}
		float width = 360.0 / RAYS;
		float step = reach / GATES;
		for (int ray = 0; ray < RAYS; ray++)
		{
			if (m_aSeen[ray] == NEVER)
				continue;
			float from = Math.Repeat(ray * width - heading + 180, 360) - 180;
			float to = from + width;
			if (side < 180)
			{
				to = Math.Min(to, side);
				from = Math.Max(from, -side);
			}
			if (to <= from)
			{
				m_aSeen[ray] = NEVER;	// out of the search area: old when it comes back
				continue;
			}
			float sinA = Math.Sin(from * Math.DEG2RAD) * step;
			float cosA = Math.Cos(from * Math.DEG2RAD) * step;
			float sinB = Math.Sin(to * Math.DEG2RAD) * step;
			float cosB = Math.Cos(to * Math.DEG2RAD) * step;
			int first = ray * GATES;
			int start = 0;
			for (int g = 1; g <= GATES; g++)
			{
				int level = m_aLevels[first + start];
				if (g < GATES && m_aLevels[first + g] == level)
					continue;
				if (level > 0)
				{
					TriMeshDrawCommand piece = m_aMeshes[level - 1];
					int corner = piece.m_Vertices.Count() / 2;
					piece.m_Vertices.Insert(x + sinA * start);
					piece.m_Vertices.Insert(y - cosA * start);
					piece.m_Vertices.Insert(x + sinA * g);
					piece.m_Vertices.Insert(y - cosA * g);
					piece.m_Vertices.Insert(x + sinB * g);
					piece.m_Vertices.Insert(y - cosB * g);
					piece.m_Vertices.Insert(x + sinB * start);
					piece.m_Vertices.Insert(y - cosB * start);
					piece.m_Indices.Insert(corner);
					piece.m_Indices.Insert(corner + 1);
					piece.m_Indices.Insert(corner + 2);
					piece.m_Indices.Insert(corner);
					piece.m_Indices.Insert(corner + 2);
					piece.m_Indices.Insert(corner + 3);
				}
				start = g;
			}
		}
	}
}
