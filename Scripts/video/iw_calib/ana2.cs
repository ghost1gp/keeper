// Análisis fino del audio del video de MW19 (MP5): envolventes por banda, onsets, comparación con wavs.
using System; using System.IO; using System.Linq; using System.Text; using System.Collections.Generic; using System.Globalization;
public static class A2 {
  static CultureInfo CI = CultureInfo.InvariantCulture;
  public static Dictionary<string, float[][]> Cache = new Dictionary<string, float[][]>();
  public static Dictionary<string, int> Rate = new Dictionary<string, int>();
  // Carga WAV PCM16/PCM24/float32, mono o estéreo (si es mono, L=R).
  public static float[][] Load(string path) {
    if (Cache.ContainsKey(path)) return Cache[path];
    var b = File.ReadAllBytes(path); int p = 12, ch = 2, bits = 16, fmt = 1, off = 0, len = 0, sr = 48000;
    while (p + 8 <= b.Length) { string id = Encoding.ASCII.GetString(b, p, 4); int l = BitConverter.ToInt32(b, p + 4);
      if (id == "fmt ") { fmt = BitConverter.ToInt16(b, p + 8); ch = BitConverter.ToInt16(b, p + 10); sr = BitConverter.ToInt32(b, p + 12); bits = BitConverter.ToInt16(b, p + 22); if (fmt == -2) fmt = BitConverter.ToInt16(b, p + 8 + 24); }
      if (id == "data") { off = p + 8; len = Math.Min(l, b.Length - off); break; } p += 8 + l + (l & 1); }
    int bps = bits / 8; int n = len / (bps * ch); var L = new float[n]; var R = new float[n];
    Func<int, float> S = o => { if (bits == 16) return BitConverter.ToInt16(b, o) / 32768f; if (bits == 24) return ((b[o] | (b[o + 1] << 8) | ((sbyte)b[o + 2] << 16))) / 8388608f; if (bits == 32 && fmt == 3) return BitConverter.ToSingle(b, o); return BitConverter.ToInt32(b, o) / 2147483648f; };
    for (int i = 0; i < n; i++) { int o = off + i * bps * ch; L[i] = S(o); R[i] = ch > 1 ? S(o + bps) : L[i]; }
    var r = new float[][] { L, R }; Cache[path] = r; Rate[path] = sr; return r; }
  static double Db(double pw) { return 10 * Math.Log10(pw + 1e-14); }
  // Biquad RBJ.
  static double[] Biquad(double[] x, int sr, string type, double f, double q) {
    double w0 = 2 * Math.PI * f / sr, c = Math.Cos(w0), s = Math.Sin(w0), al = s / (2 * q); double b0, b1, b2, a0, a1, a2;
    if (type == "lp") { b0 = (1 - c) / 2; b1 = 1 - c; b2 = (1 - c) / 2; } else { b0 = (1 + c) / 2; b1 = -(1 + c); b2 = (1 + c) / 2; }
    a0 = 1 + al; a1 = -2 * c; a2 = 1 - al; var y = new double[x.Length]; double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    for (int i = 0; i < x.Length; i++) { double v = (b0 * x[i] + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2) / a0; x2 = x1; x1 = x[i]; y2 = y1; y1 = v; y[i] = v; } return y; }
  static double[] Mid(string path, int a, int b) { var d = Load(path); a = Math.Max(0, a); b = Math.Min(b, d[0].Length); var m = new double[Math.Max(b - a, 0)]; for (int i = a; i < b; i++) m[i - a] = 0.5 * (d[0][i] + d[1][i]); return m; }
  static double[] Band(double[] m, int sr, string band) {
    if (band == "sub") return Biquad(Biquad(m, sr, "lp", 100, 0.707), sr, "lp", 100, 0.707);
    if (band == "low") return Biquad(Biquad(m, sr, "hp", 100, 0.707), sr, "lp", 500, 0.707);
    if (band == "mid") return Biquad(Biquad(m, sr, "hp", 500, 0.707), sr, "lp", 3000, 0.707);
    if (band == "hi") return Biquad(Biquad(m, sr, "hp", 3000, 0.707), sr, "hp", 3000, 0.707);
    return m; }
  static double Pw(double[] x, int a, int b) { double s = 0; a = Math.Max(a, 0); b = Math.Min(b, x.Length); for (int i = a; i < b; i++) s += x[i] * x[i]; return s / Math.Max(b - a, 1); }
  // Envolvente por bandas: t, total, sub(<100), low(100-500), mid(0.5-3k), hi(>3k), lado-centro.
  public static string Env(string path, double t0, double t1, double ms) {
    var d = Load(path); int sr = Rate[path]; int pad = sr / 10; int a = (int)(t0 * sr), b = (int)(t1 * sr);
    var m = Mid(path, a - pad, b); var bands = new[] { "all", "sub", "low", "mid", "hi" }.Select(x => Band(m, sr, x)).ToArray();
    int w = (int)(sr * ms / 1000); var sb = new StringBuilder(); sb.AppendLine("     t    total   sub   low   mid    hi   side");
    for (int s = a; s + w <= Math.Min(b, d[0].Length); s += w) { int k = s - (a - pad); double ss = 0, mm = 0;
      for (int i = s; i < s + w; i++) { double M = 0.5 * (d[0][i] + d[1][i]), Sd = 0.5 * (d[0][i] - d[1][i]); ss += Sd * Sd; mm += M * M; }
      sb.AppendLine(string.Format(CI, "{0,7:F3} {1}  {2,5:F1}", s / (double)sr, string.Join(" ", bands.Select(x => Db(Pw(x, k, k + w)).ToString("F1", CI).PadLeft(5))), Db(ss) - Db(mm))); }
    return sb.ToString(); }
  // Onsets por salto de agudos (>3 kHz) en ventanas de 1 ms.
  public static List<double> Onsets(string path, double t0, double t1, double jump, double minGap, double minLevel) {
    var d = Load(path); int sr = Rate[path]; int a = (int)(t0 * sr), b = Math.Min((int)(t1 * sr), d[0].Length); var m = Mid(path, a, b);
    var hi = Band(m, sr, "hi"); int w = sr / 1000; var e = new List<double>(); var full = new List<double>();
    for (int s = 0; s + w <= m.Length; s += w) { e.Add(Db(Pw(hi, s, s + w))); full.Add(Db(Pw(m, s, s + w))); }
    var res = new List<double>(); double last = -9;
    for (int k = 12; k < e.Count; k++) { double mn = 1e9; for (int j = k - 10; j < k - 1; j++) mn = Math.Min(mn, e[j]);
      double t = t0 + k * 0.001; if (e[k] - mn > jump && full[k] > minLevel && t - last > minGap) { res.Add(t); last = t; } }
    return res; }
  public static string OnsetList(string path, double t0, double t1, double jump, double minGap, double minLevel) {
    var o = Onsets(path, t0, t1, jump, minGap, minLevel); var sb = new StringBuilder(); double prev = -1;
    var d = Load(path); int sr = Rate[path];
    foreach (var t in o) { int s = (int)(t * sr); var m = Mid(path, s, s + sr / 100); double pk = 0; foreach (var v in m) pk = Math.Max(pk, Math.Abs(v));
      sb.AppendLine(string.Format(CI, "{0,7:F3}  +{1,5:F0} ms  10ms {2,6:F1} dB  pico {3,6:F1} dBFS", t, prev < 0 ? 0 : (t - prev) * 1000, Db(Pw(m, 0, m.Length)), 20 * Math.Log10(pk + 1e-9))); prev = t; }
    return sb.ToString(); }
  // Info de un wav: duración, pico, RMS de 0-50 ms, caída -20/-40 dB desde el pico (5 ms), bandas en 0-15/15-120/120-400 ms.
  public static string WavInfo(string path) {
    var d = Load(path); int sr = Rate[path]; var m = Mid(path, 0, d[0].Length); double pk = 0; int pki = 0; for (int i = 0; i < m.Length; i++) if (Math.Abs(m[i]) > pk) { pk = Math.Abs(m[i]); pki = i; }
    int w = sr / 200; var env = new List<double>(); for (int s = 0; s + w <= m.Length; s += w) env.Add(Db(Pw(m, s, s + w))); double mx = env.Max(); int mk = env.IndexOf(mx);
    Func<double, double> fall = th => { for (int k = mk; k < env.Count; k++) if (env[k] < mx - th) return k * 0.005; return double.NaN; };
    int on = 0; for (int i = 0; i < m.Length; i++) if (Math.Abs(m[i]) > pk * 0.1) { on = i; break; }
    double cl = 0, sl = 0, sr2 = 0; for (int i = 0; i < d[0].Length; i++) { cl += d[0][i] * d[1][i]; sl += d[0][i] * d[0][i]; sr2 += d[1][i] * d[1][i]; }
    var bands = new[] { "sub", "low", "mid", "hi" }.Select(x => Band(m, sr, x)).ToArray();
    Func<double, double, string> seg = (x0, x1) => string.Join(" ", bands.Select(bb => Db(Pw(bb, on + (int)(x0 * sr), on + (int)(x1 * sr))).ToString("F1", CI).PadLeft(6)));
    return string.Format(CI, "{0,-48} {1,5:F2}s sr{2} pico {3,5:F1} dBFS @{4,4:F0}ms ataque@{5,4:F0}ms max5ms {6,5:F1} -20dB@{7:F2}s -40dB@{8:F2}s corrLR {9:F2} | 0-15:[{10}] 15-120:[{11}] 120-400:[{12}]",
      Path.GetFileNameWithoutExtension(path), m.Length / (double)sr, sr, 20 * Math.Log10(pk + 1e-9), pki * 1000.0 / sr, on * 1000.0 / sr, mx, fall(20), fall(40), cl / Math.Sqrt(sl * sr2 + 1e-20), seg(0, 0.015), seg(0.015, 0.12), seg(0.12, 0.4)); }
  // Envolvente (5 ms) de un wav, desde el ataque, en dB: total/sub/hi.
  public static string WavEnv(string path, double until, double ms) {
    var d = Load(path); int sr = Rate[path]; var m = Mid(path, 0, d[0].Length); double pk = m.Max(x => Math.Abs(x)); int on = 0; for (int i = 0; i < m.Length; i++) if (Math.Abs(m[i]) > pk * 0.1) { on = i; break; }
    var sub = Band(m, sr, "sub"); var hi = Band(m, sr, "hi"); var mid = Band(m, sr, "mid"); int w = (int)(sr * ms / 1000); var sb = new StringBuilder();
    for (int s = on; s + w <= Math.Min(m.Length, on + (int)(until * sr)); s += w) sb.AppendLine(string.Format(CI, "{0,6:F3} {1,6:F1} {2,6:F1} {3,6:F1} {4,6:F1}", (s - on) / (double)sr, Db(Pw(m, s, s + w)), Db(Pw(sub, s, s + w)), Db(Pw(mid, s, s + w)), Db(Pw(hi, s, s + w))));
    return sb.ToString(); }
}
public static class A3 {
  static CultureInfo CI = CultureInfo.InvariantCulture;
  static double Db(double pw) { return 10 * Math.Log10(pw + 1e-14); }
  // Envolvente compacta: una línea por tiro esperado (t0 + k*period), columnas cada 'ms' ms de 'band' (all/sub/low/mid/hi) desde -pre.
  public static string Grid(string path, double t0, int n, double period, string band, double ms, double pre, double len) {
    var d = A2.Load(path); int sr = A2.Rate[path]; var sb = new StringBuilder();
    int a = (int)((t0 - 0.2) * sr), b = Math.Min((int)((t0 + n * period + len / 1000 + 0.2) * sr), d[0].Length);
    var m = new double[b - a]; for (int i = a; i < b; i++) m[i - a] = 0.5 * (d[0][i] + d[1][i]);
    var f = (double[])typeof(A2).GetMethod("Band", System.Reflection.BindingFlags.NonPublic | System.Reflection.BindingFlags.Static).Invoke(null, new object[] { m, sr, band });
    int w = (int)(sr * ms / 1000);
    for (int k = 0; k < n; k++) { double t = t0 + k * period; int s = (int)((t - pre) * sr) - a; var row = new List<string>();
      for (int j = 0; j * ms < len; j++) { double p = 0; for (int i = s + j * w; i < s + (j + 1) * w; i++) p += f[i] * f[i]; row.Add(Db(p / w).ToString("F0", CI).PadLeft(4)); }
      sb.AppendLine(string.Format(CI, "{0,7:F3} {1}", t, string.Join("", row))); }
    return sb.ToString(); }
  // Busca el onset real cerca de t (máximo salto de agudos en ±win).
  public static double Refine(string path, double t, double win) {
    var d = A2.Load(path); int sr = A2.Rate[path]; int w = sr / 1000; double best = -1e9, bt = t;
    for (double x = t - win; x <= t + win; x += 0.001) { int s = (int)(x * sr); double p1 = 0, p0 = 0;
      for (int i = s; i < s + w; i++) { double v = 0.5 * ((d[0][i] - d[0][i - 1]) + (d[1][i] - d[1][i - 1])); p1 += v * v; }
      for (int i = s - 4 * w; i < s - 2 * w; i++) { double v = 0.5 * ((d[0][i] - d[0][i - 1]) + (d[1][i] - d[1][i - 1])); p0 += v * v; }
      double j = Db(p1) - Db(p0 / 2); if (j > best) { best = j; bt = x; } }
    return bt; }
}
public static class A4 {
  static CultureInfo CI = CultureInfo.InvariantCulture;
  static double Db(double pw) { return 10 * Math.Log10(pw + 1e-14); }
  static double[] B(double[] m, int sr, string band) { return (double[])typeof(A2).GetMethod("Band", System.Reflection.BindingFlags.NonPublic | System.Reflection.BindingFlags.Static).Invoke(null, new object[] { m, sr, band }); }
  static double P(double[] x, int a, int b) { double s = 0; a = Math.Max(a, 0); b = Math.Min(b, x.Length); for (int i = a; i < b; i++) s += x[i] * x[i]; return Db(s / Math.Max(b - a, 1)); }
  static double Mx(double[] x, int a, int b, int w) { double best = -200; for (int s = Math.Max(a, 0); s + w <= Math.Min(b, x.Length); s += w / 2) best = Math.Max(best, P(x, s, s + w)); return best; }
  // Estampidos (pico de agudos > thr dB en ventanas de 2 ms, separación mínima gapMs) y rasgos de cada uno.
  public static string Bangs(string path, double t0, double t1, double thr, double gapMs) {
    var d = A2.Load(path); int sr = A2.Rate[path]; int a = (int)((t0 - 0.1) * sr), b = Math.Min((int)((t1 + 0.4) * sr), d[0].Length);
    var m = new double[b - a]; for (int i = a; i < b; i++) m[i - a] = 0.5 * (d[0][i] + d[1][i]);
    var hi = B(m, sr, "hi"); var mid = B(m, sr, "mid"); var sub = B(m, sr, "sub"); var low = B(m, sr, "low");
    int w = sr / 500; var e = new List<double>(); for (int s = 0; s + w <= m.Length; s += w) e.Add(P(hi, s, s + w));
    var peaks = new List<int>(); int gap = (int)(gapMs / 2);
    for (int k = 2; k < e.Count - 2; k++) { if (e[k] < thr) continue; double t = (a + k * w) / (double)sr; if (t < t0 || t > t1) continue;
      bool isMax = true; for (int j = Math.Max(0, k - 6); j <= Math.Min(e.Count - 1, k + 6); j++) if (e[j] > e[k]) { isMax = false; break; }
      if (!isMax) continue; if (peaks.Count > 0 && k - peaks[peaks.Count - 1] < gap) { if (e[k] > e[peaks[peaks.Count - 1]]) peaks[peaks.Count - 1] = k; continue; } peaks.Add(k); }
    var sb = new StringBuilder(); sb.AppendLine("     t      dT   hiBang  preClk(-16..-4)  sub(+5..+50)  low(+5..+50)  mid(+40..+60)  hi(+40..+60)  mid(+60..+75)");
    double prev = -1; int ms = sr / 1000;
    foreach (var k in peaks) { int s = k * w; double t = (a + s) / (double)sr;
      sb.AppendLine(string.Format(CI, "{0,8:F3} {1,5:F0} {2,7:F1} {3,10:F1} {4,13:F1} {5,13:F1} {6,13:F1} {7,13:F1} {8,13:F1}", t, prev < 0 ? 0 : (t - prev) * 1000, e[k],
        Mx(hi, s - 16 * ms, s - 4 * ms, 2 * ms), P(sub, s + 5 * ms, s + 50 * ms), P(low, s + 5 * ms, s + 50 * ms), P(mid, s + 40 * ms, s + 60 * ms), P(hi, s + 40 * ms, s + 60 * ms), P(mid, s + 60 * ms, s + 75 * ms))); prev = t; }
    return sb.ToString(); }
}
public static class A5 {
  static CultureInfo CI = CultureInfo.InvariantCulture;
  static double Db(double pw) { return 10 * Math.Log10(pw + 1e-14); }
  static double[] B(double[] m, int sr, string band) { return (double[])typeof(A2).GetMethod("Band", System.Reflection.BindingFlags.NonPublic | System.Reflection.BindingFlags.Static).Invoke(null, new object[] { m, sr, band }); }
  // Promedio (en potencia) de la envolvente de varios tiros alineados al estampido.
  public static string Avg(string path, string times, string band, double ms, double preMs, double lenMs) {
    var d = A2.Load(path); int sr = A2.Rate[path]; var ts = times.Split(';').Select(x => double.Parse(x, CI)).ToArray(); int cols = (int)(lenMs / ms); var acc = new double[cols];
    foreach (var t in ts) { int a = (int)((t - 0.25) * sr), b = (int)((t + lenMs / 1000 + 0.25) * sr); var m = new double[b - a]; for (int i = a; i < b; i++) m[i - a] = 0.5 * (d[0][i] + d[1][i]);
      var f = B(m, sr, band); int w = (int)(sr * ms / 1000); int s0 = (int)((t - preMs / 1000) * sr) - a;
      for (int j = 0; j < cols; j++) { double p = 0; for (int i = s0 + j * w; i < s0 + (j + 1) * w; i++) p += f[i] * f[i]; acc[j] += p / w; } }
    return string.Join("", acc.Select(x => Db(x / ts.Length).ToString("F0", CI).PadLeft(4))); }
}
public static class A6 {
  static CultureInfo CI = CultureInfo.InvariantCulture;
  static double Db(double pw) { return 10 * Math.Log10(pw + 1e-14); }
  // Niveles medios (dB) de un wav en tramos desde el ataque (10 % del pico): 0-15, 15-120, 120-400, 400-1000 ms; y onset en ms.
  public static string Segs(string path) {
    var d = A2.Load(path); int sr = A2.Rate[path]; int n = d[0].Length; var m = new double[n]; double pk = 0; for (int i = 0; i < n; i++) { m[i] = 0.5 * (d[0][i] + d[1][i]); pk = Math.Max(pk, Math.Abs(m[i])); }
    int on = 0; for (int i = 0; i < n; i++) if (Math.Abs(m[i]) > pk * 0.1) { on = i; break; }
    Func<double, double, double> P = (x0, x1) => { int a = on + (int)(x0 * sr / 1000), b = Math.Min(on + (int)(x1 * sr / 1000), n); if (b <= a) return -200; double s = 0; for (int i = a; i < b; i++) s += m[i] * m[i]; return Db(s / (b - a)); };
    return string.Format(CI, "{0,-42} onset {1,4:F0} ms | 0-15 {2,6:F1} | 15-120 {3,6:F1} | 120-400 {4,6:F1} | 400-1000 {5,6:F1} | 1000-2000 {6,6:F1}", Path.GetFileNameWithoutExtension(path), on * 1000.0 / sr, P(0, 15), P(15, 120), P(120, 400), P(400, 1000), P(1000, 2000)); }
}
public static class Fit {
  static CultureInfo CI = CultureInfo.InvariantCulture;
  static double Db(double pw) { return 10 * Math.Log10(pw + 1e-14); }
  static double[] B(double[] m, int sr, string band) { return (double[])typeof(A2).GetMethod("Band", System.Reflection.BindingFlags.NonPublic | System.Reflection.BindingFlags.Static).Invoke(null, new object[] { m, sr, band }); }
  public static string[] Bands = { "sub", "low", "mid", "hi" };
  public static double[][] Wins = { new[] { 0.0, 15 }, new[] { 15.0, 45 }, new[] { 45.0, 70 }, new[] { 70.0, 120 }, new[] { 120.0, 250 }, new[] { 250.0, 400 } };
  // Celdas banda x ventana (potencia media) de una señal mono m, con el cero en la muestra z.
  static double[] Cells(double[] m, int sr, int z) {
    var res = new double[Bands.Length * Wins.Length]; int k = 0;
    foreach (var bn in Bands) { var f = B(m, sr, bn); foreach (var w in Wins) { int a = z + (int)(w[0] * sr / 1000), b = Math.Min(z + (int)(w[1] * sr / 1000), f.Length); double s = 0; for (int i = Math.Max(a, 0); i < b; i++) s += f[i] * f[i]; res[k++] = b > a ? s / (b - a) : 0; } }
    return res; }
  // Promedio de celdas de varios wav (ms = alineación del "cero" dentro del archivo).
  public static double[] WavCells(string paths, double zeroMs) {
    double[] acc = null; int n = 0;
    foreach (var p in paths.Split(';')) { var d = A2.Load(p); int sr = A2.Rate[p]; int pad = sr; var m = new double[d[0].Length + 2 * pad];
      for (int i = 0; i < d[0].Length; i++) m[pad + i] = 0.5 * (d[0][i] + d[1][i]);
      var c = Cells(m, sr, pad + (int)(zeroMs * sr / 1000)); if (acc == null) acc = new double[c.Length]; for (int i = 0; i < c.Length; i++) acc[i] += c[i]; n++; }
    for (int i = 0; i < acc.Length; i++) acc[i] /= n; return acc; }
  public static double[] VideoCells(string path, string times) {
    var d = A2.Load(path); int sr = A2.Rate[path]; double[] acc = null; int n = 0;
    foreach (var ts in times.Split(';')) { double t = double.Parse(ts, CI); int a = (int)((t - 0.3) * sr), b = (int)((t + 0.7) * sr); var m = new double[b - a]; for (int i = a; i < b; i++) m[i - a] = 0.5 * (d[0][i] + d[1][i]);
      var c = Cells(m, sr, (int)(0.3 * sr)); if (acc == null) acc = new double[c.Length]; for (int i = 0; i < c.Length; i++) acc[i] += c[i]; n++; }
    for (int i = 0; i < acc.Length; i++) acc[i] /= n; return acc; }
  // Ajuste no negativo de ganancias (potencia) minimizando el error relativo en dB aproximado.
  public static string Solve(double[] video, double[][] layers, string names) {
    int L = layers.Length, C = video.Length; var g = new double[L]; for (int i = 0; i < L; i++) g[i] = 0.1;
    Func<double> cost = () => { double s = 0; for (int c = 0; c < C; c++) { double y = 0; for (int i = 0; i < L; i++) y += g[i] * layers[i][c]; double e = Db(y) - Db(video[c]); s += e * e; } return s; };
    double step = 1.0;
    for (int it = 0; it < 4000; it++) { for (int i = 0; i < L; i++) { double best = cost(); foreach (var f in new[] { Math.Pow(10, step / 10), Math.Pow(10, -step / 10) }) { double old = g[i]; g[i] *= f; double c2 = cost(); if (c2 < best) best = c2; else g[i] = old; } } if (it % 400 == 399) step *= 0.5; }
    var nm = names.Split(';'); var sb = new StringBuilder();
    sb.AppendLine(string.Format(CI, "error rms {0:F2} dB por celda", Math.Sqrt(cost() / C)));
    for (int i = 0; i < L; i++) sb.AppendLine(string.Format(CI, "  {0,-10} ganancia {1,6:F1} dB  (relativa al estampido {2,6:F1} dB, lineal {3:F2})", nm[i], Db(g[i]), Db(g[i]) - Db(g[0]), Math.Sqrt(g[i] / g[0])));
    sb.AppendLine("  celda (banda ventana): video / modelo (dB)");
    int k = 0; foreach (var bn in Bands) { var row = new List<string>(); foreach (var w in Wins) { double y = 0; for (int i = 0; i < L; i++) y += g[i] * layers[i][k]; row.Add(string.Format(CI, "{0}-{1}:{2,5:F1}/{3,5:F1}", w[0], w[1], Db(video[k]), Db(y))); k++; } sb.AppendLine("  " + bn.PadRight(4) + string.Join("  ", row)); }
    return sb.ToString(); }
}
public static class Fit2 {
  // Como Fit.WavCells pero con un fundido lineal que empieza fadeAtMs después del cero y dura fadeLenMs.
  public static double[] WavCellsFade(string paths, double zeroMs, double fadeAtMs, double fadeLenMs) {
    double[] acc = null; int n = 0;
    foreach (var p in paths.Split(';')) { var d = A2.Load(p); int sr = A2.Rate[p]; int pad = sr; var m = new double[d[0].Length + 2 * pad];
      int z = (int)(zeroMs * sr / 1000), f0 = z + (int)(fadeAtMs * sr / 1000), fl = Math.Max(1, (int)(fadeLenMs * sr / 1000));
      for (int i = 0; i < d[0].Length; i++) { double g = i < f0 ? 1 : Math.Max(0, 1 - (i - f0) / (double)fl); m[pad + i] = g * 0.5 * (d[0][i] + d[1][i]); }
      var mi = typeof(Fit).GetMethod("Cells", System.Reflection.BindingFlags.NonPublic | System.Reflection.BindingFlags.Static);
      var c = (double[])mi.Invoke(null, new object[] { m, sr, pad + z }); if (acc == null) acc = new double[c.Length]; for (int i = 0; i < c.Length; i++) acc[i] += c[i]; n++; }
    for (int i = 0; i < acc.Length; i++) acc[i] /= n; return acc; }
}
public static class Peaks {
  static CultureInfo CI = CultureInfo.InvariantCulture;
  // Picos espectrales (FFT 8192, Hann) entre f0 y f1 Hz de un tramo; los n más altos.
  public static string Top(string path, double t0, double t1, double f0, double f1, int n) {
    var d = A2.Load(path); int sr = A2.Rate[path]; int N = 8192; var acc = new double[N / 2]; int cnt = 0;
    for (int s = (int)(t0 * sr); s + N <= Math.Min((int)(t1 * sr) + N, d[0].Length); s += N / 2) { var re = new double[N]; var im = new double[N];
      for (int i = 0; i < N; i++) re[i] = 0.5 * (d[0][s + i] + d[1][s + i]) * (0.5 - 0.5 * Math.Cos(2 * Math.PI * i / (N - 1)));
      var mi = typeof(A2).Assembly.GetType("AudioAna"); FFT(re, im); for (int i = 0; i < N / 2; i++) acc[i] += re[i] * re[i] + im[i] * im[i]; cnt++; if (s > (int)(t1 * sr)) break; }
    var list = new List<Tuple<double, double>>();
    for (int i = 2; i < N / 2 - 2; i++) { double f = i * (double)sr / N; if (f < f0 || f > f1) continue; if (acc[i] > acc[i - 1] && acc[i] > acc[i + 1] && acc[i] > acc[i - 2] && acc[i] > acc[i + 2]) list.Add(Tuple.Create(f, 10 * Math.Log10(acc[i] / cnt + 1e-20))); }
    return string.Join("  ", list.OrderByDescending(x => x.Item2).Take(n).OrderBy(x => x.Item1).Select(x => string.Format(CI, "{0:F0}Hz({1:F0})", x.Item1, x.Item2))); }
  static void FFT(double[] re, double[] im) { int n = re.Length;
    for (int i = 1, j = 0; i < n; i++) { int bit = n >> 1; for (; (j & bit) != 0; bit >>= 1) j ^= bit; j ^= bit; if (i < j) { var t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; } }
    for (int len = 2; len <= n; len <<= 1) { double ang = -2 * Math.PI / len; double wr = Math.Cos(ang), wi = Math.Sin(ang);
      for (int i = 0; i < n; i += len) { double cr = 1, ci = 0; for (int k = 0; k < len / 2; k++) { int u = i + k, v = i + k + len / 2;
        double xr = re[v] * cr - im[v] * ci, xi = re[v] * ci + im[v] * cr; re[v] = re[u] - xr; im[v] = im[u] - xi; re[u] += xr; im[u] += xi;
        double ncr = cr * wr - ci * wi; ci = cr * wi + ci * wr; cr = ncr; } } } }
}
