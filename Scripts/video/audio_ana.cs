// Análisis de audio de disparos (video de MW19 o grabación de keeper) sin ffmpeg: WAV PCM 16 bits.
// Uso desde PowerShell: Add-Type -Path audio_ana.cs; [AudioAna]::Onsets(wav, t0, t1) / [AudioAna]::Bursts(...) / [AudioAna]::Shot(...)
// - Onsets: cada disparo por el salto de la energía de agudos (derivada de la señal) en ventanas de 1 ms.
// - Bursts: agrupa disparos (intervalo < 0,25 s): cantidad, intervalo medio (RPM), nivel de cada tiro y del primero.
// - Shot: un disparo aislado o el último de una ráfaga: bandas por tramo (ataque 0-15 ms, cuerpo 15-120 ms, cola
//   120-400 ms, cola larga 0,4-1,5 s), decaimiento (-10/-20/-30 dB desde el pico), correlación L/R y ancho estéreo.
using System; using System.IO; using System.Linq; using System.Text; using System.Collections.Generic; using System.Globalization;
public static class AudioAna {
  static CultureInfo CI = CultureInfo.InvariantCulture;
  static string cachePath; static float[] L, R; static int SR;
  // Nivel mínimo (dB, 10 ms) para contar un disparo: deja afuera ecos y transitorios de la cola.
  public static double MinLevelDb = -100;
  static void Load(string path) {
    if (cachePath == path) return;
    var b = File.ReadAllBytes(path); int p = 12, ch = 2, bits = 16, off = 0, len = 0; SR = 48000;
    while (p + 8 <= b.Length) { string id = Encoding.ASCII.GetString(b, p, 4); int l = BitConverter.ToInt32(b, p + 4);
      if (id == "fmt ") { ch = BitConverter.ToInt16(b, p + 10); SR = BitConverter.ToInt32(b, p + 12); bits = BitConverter.ToInt16(b, p + 22); }
      if (id == "data") { off = p + 8; len = Math.Min(l, b.Length - off); break; } p += 8 + l; }
    int n = len / (2 * ch); L = new float[n]; R = new float[n];
    // Más de 2 canales (keeper graba 7.1: FL FR FC LFE BL BR SL SR): mezcla a estéreo con centro, LFE y traseros a -3 dB.
    for (int i = 0; i < n; i++) { int o = off + i * 2 * ch; Func<int, float> S = c => BitConverter.ToInt16(b, o + 2 * c) / 32768f;
      if (ch >= 6) { float c3 = 0.7071f * (S(2) + S(3)); float l = S(0) + c3 + 0.7071f * S(4), r = S(1) + c3 + 0.7071f * S(5); if (ch >= 8) { l += 0.7071f * S(6); r += 0.7071f * S(7); } L[i] = l; R[i] = r; }
      else { L[i] = S(0); R[i] = ch > 1 ? S(1) : L[i]; } }
    cachePath = path; }
  static double Db(double pw) { return 10 * Math.Log10(pw + 1e-12); }
  // Energía media (L+R)/2 entre a y b (muestras).
  static double Pow(int a, int b) { double s = 0; a = Math.Max(a, 0); b = Math.Min(b, L.Length); for (int i = a; i < b; i++) { double m = 0.5 * (L[i] + R[i]); s += m * m; } return s / Math.Max(b - a, 1); }
  public static List<double> OnsetTimes(string wav, double t0, double t1, double jumpDb, double minGap) {
    Load(wav); int w = SR / 1000, a = (int)(t0 * SR), z = Math.Min((int)(t1 * SR), L.Length - 1);
    var hf = new List<double>();
    for (int s = a; s + w < z; s += w) { double e = 0; for (int i = s + 1; i < s + w; i++) { double d = 0.5 * ((L[i] - L[i-1]) + (R[i] - R[i-1])); e += d * d; } hf.Add(Db(e / w)); }
    var res = new List<double>(); double last = -9;
    for (int k = 12; k < hf.Count; k++) { double mn = 1e9; for (int j = k - 12; j < k - 2; j++) mn = Math.Min(mn, hf[j]);
      double t = t0 + k * 0.001; if (hf[k] - mn > jumpDb && hf[k] > -45 && t - last > minGap) { int ss = (int)(t * SR); if (Db(Pow(ss, ss + SR / 100)) > MinLevelDb) { res.Add(t); last = t; } } }
    return res; }
  public static string Onsets(string wav, double t0, double t1, double jumpDb, double minGap) {
    var sb = new StringBuilder(); foreach (var t in OnsetTimes(wav, t0, t1, jumpDb, minGap)) sb.AppendLine(t.ToString("F3", CI)); return sb.ToString(); }
  public static string Bursts(string wav, double t0, double t1, double jumpDb, double minGap) {
    var on = OnsetTimes(wav, t0, t1, jumpDb, minGap); var sb = new StringBuilder(); int i = 0;
    while (i < on.Count) { int j = i; while (j + 1 < on.Count && on[j + 1] - on[j] < 0.25) j++;
      int n = j - i + 1; double ioi = n > 1 ? (on[j] - on[i]) / (n - 1) : 0;
      var lv = new List<double>(); for (int k = i; k <= j; k++) { int s = (int)(on[k] * SR); lv.Add(Db(Pow(s, s + SR / 100))); }
      sb.AppendLine(string.Format(CI, "{0,8:F3}-{1,8:F3}  tiros {2,3}  intervalo {3,5:F1} ms ({4,4:F0} rpm)  primero {5,6:F1} dB  resto medio {6,6:F1} dB",
        on[i], on[j], n, ioi * 1000, ioi > 0 ? 60 / ioi : 0, lv[0], n > 1 ? lv.Skip(1).Average() : double.NaN));
      i = j + 1; }
    return sb.ToString(); }
  // FFT radix-2 in place.
  static void Fft(double[] re, double[] im) { int n = re.Length;
    for (int i = 1, j = 0; i < n; i++) { int bit = n >> 1; for (; (j & bit) != 0; bit >>= 1) j ^= bit; j ^= bit; if (i < j) { var t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; } }
    for (int len = 2; len <= n; len <<= 1) { double ang = -2 * Math.PI / len; double wr = Math.Cos(ang), wi = Math.Sin(ang);
      for (int i = 0; i < n; i += len) { double cr = 1, ci = 0; for (int k = 0; k < len / 2; k++) { int u = i + k, v = i + k + len / 2;
        double xr = re[v] * cr - im[v] * ci, xi = re[v] * ci + im[v] * cr; re[v] = re[u] - xr; im[v] = im[u] - xi; re[u] += xr; im[u] += xi;
        double ncr = cr * wr - ci * wi; ci = cr * wi + ci * wr; cr = ncr; } } } }
  static readonly double[] Edges = { 20, 80, 250, 1000, 4000, 10000, 20000 };
  static readonly string[] BandNames = { "sub", "graves", "medios-graves", "medios", "agudos", "aire" };
  // Energía por banda (dB) de un tramo [a, b) en muestras, promediando FFTs de 4096 con ventana de Hann.
  static double[] Bands(int a, int b) { int N = 4096; var acc = new double[Edges.Length - 1]; int cnt = 0;
    for (int s = a; s < b; s += N / 2) { var re = new double[N]; var im = new double[N];
      for (int i = 0; i < N; i++) { int k = s + i; double v = (k >= 0 && k < L.Length && k < b) ? 0.5 * (L[k] + R[k]) : 0; re[i] = v * (0.5 - 0.5 * Math.Cos(2 * Math.PI * i / (N - 1))); }
      Fft(re, im); for (int i = 1; i < N / 2; i++) { double f = i * (double)SR / N; double p = re[i] * re[i] + im[i] * im[i];
        for (int e = 0; e < acc.Length; e++) if (f >= Edges[e] && f < Edges[e + 1]) acc[e] += p; } cnt++; if (b - a < N) break; }
    return acc.Select(x => Db(x / Math.Max(cnt, 1))).ToArray(); }
  static double Corr(int a, int b) { double sl = 0, sr = 0, slr = 0; for (int i = Math.Max(a, 0); i < Math.Min(b, L.Length); i++) { sl += L[i] * L[i]; sr += R[i] * R[i]; slr += L[i] * R[i]; } return slr / Math.Sqrt(sl * sr + 1e-20); }
  static double Side(int a, int b) { double m = 0, s = 0; for (int i = Math.Max(a, 0); i < Math.Min(b, L.Length); i++) { double mm = 0.5 * (L[i] + R[i]), ss = 0.5 * (L[i] - R[i]); m += mm * mm; s += ss * ss; } return Db(s) - Db(m); }
  public static string Shot(string wav, double t, double until) {
    Load(wav); int s = (int)(t * SR); int end = Math.Min((int)(until * SR), L.Length);
    var sb = new StringBuilder();
    // Envolvente en ventanas de 5 ms desde el disparo y tiempos de caída desde el pico.
    int w = SR / 200; double peak = -200; int peakK = 0; var env = new List<double>();
    for (int k = 0; s + (k + 1) * w < end; k++) { double d = Db(Pow(s + k * w, s + (k + 1) * w)); env.Add(d); if (k < 10 && d > peak) { peak = d; peakK = k; } }
    Func<double, double> fall = th => { for (int k = peakK; k < env.Count; k++) if (env[k] < peak - th) return k * 0.005; return double.NaN; };
    sb.AppendLine(string.Format(CI, "disparo {0:F3} s  pico {1:F1} dB  cae -10 dB a {2:F3} s, -20 dB a {3:F3} s, -30 dB a {4:F3} s, -40 dB a {5:F3} s",
      t, peak, fall(10), fall(20), fall(30), fall(40)));
    var segs = new[] { Tuple.Create("ataque 0-15 ms", 0.0, 0.015), Tuple.Create("cuerpo 15-120 ms", 0.015, 0.12), Tuple.Create("cola 0,12-0,4 s", 0.12, 0.4), Tuple.Create("cola larga 0,4-1,5 s", 0.4, 1.5) };
    sb.AppendLine("  tramo                 " + string.Join(" ", BandNames.Select(x => x.PadLeft(13))) + "   nivel   corrLR  lado-centro");
    foreach (var g in segs) { int a = s + (int)(g.Item2 * SR), b = Math.Min(s + (int)(g.Item3 * SR), end); if (b - a < 64) continue;
      var bd = Bands(a, b); sb.AppendLine(string.Format(CI, "  {0,-21} {1}   {2,6:F1}  {3,6:F2}  {4,6:F1} dB", g.Item1, string.Join(" ", bd.Select(x => x.ToString("F1", CI).PadLeft(13))), Db(Pow(a, b)), Corr(a, b), Side(a, b))); }
    return sb.ToString(); }
  // Promedio por tiro dentro de una ráfaga de cadencia fija: cada tiro se ubica en el máximo de agudos a +-20 ms del
  // período esperado; bandas del ataque (0-15 ms) y del cuerpo (15 ms hasta el tiro siguiente), nivel y ancho estéreo.
  public static string Burst(string wav, string name, double t0, double t1, double periodMs) {
    Load(wav); var on = OnsetTimes(wav, t0 - 0.01, t1 + 0.01, 6, 0.03); var shots = new List<double>();
    for (double t = t0; t <= t1 + 1e-6; t += periodMs / 1000) { double best = -1; foreach (var o in on) if (Math.Abs(o - t) < 0.02 && (best < 0 || Math.Abs(o - t) < Math.Abs(best - t))) best = o; shots.Add(best > 0 ? best : t); }
    int nb = Edges.Length - 1; var atk = new double[nb]; var body = new double[nb]; double lvA = 0, lvB = 0, cor = 0, side = 0; int n = 0;
    foreach (var t in shots) { int s = (int)(t * SR), a2 = s + (int)(0.015 * SR), b2 = s + (int)(periodMs / 1000 * SR) - (int)(0.002 * SR);
      var ba = Bands(s, a2); var bb = Bands(a2, b2); for (int e = 0; e < nb; e++) { atk[e] += Math.Pow(10, ba[e] / 10); body[e] += Math.Pow(10, bb[e] / 10); }
      lvA += Pow(s, a2); lvB += Pow(a2, b2); cor += Corr(s, b2); side += Side(s, b2); n++; }
    Func<double[], string> fmt = arr => string.Join(" ", arr.Select(x => Db(x / n).ToString("F1", CI).PadLeft(8)));
    return string.Format(CI, "{0,-14} {1,3} tiros  ataque {2,6:F1} dB [{3}]  cuerpo {4,6:F1} dB [{5}]  corrLR {6:F2}  lado {7:F1} dB",
      name, n, Db(lvA / n), fmt(atk), Db(lvB / n), fmt(body), cor / n, side / n); }
  // Resumen de un tiro suelto: bloque 0-100 ms (nivel medio y desvío de la envolvente de 2 ms = cuán plano es), colas
  // relativas al bloque (0,12-0,4 s y 0,4-1,5 s) y cuándo cae 20 y 40 dB por debajo del bloque.
  public static string Profile(string wav, string name, double t, double until) {
    Load(wav); int s = (int)(t * SR), w = SR / 500; var e = new List<double>();
    for (int k = 0; k < 50; k++) e.Add(Db(Pow(s + k * w, s + (k + 1) * w)));
    double m = e.Average(), sd = Math.Sqrt(e.Select(x => (x - m) * (x - m)).Average());
    int end = Math.Min((int)(until * SR), L.Length); double t20 = double.NaN, t40 = double.NaN; int w5 = SR / 200;
    for (int k = 20; s + (k + 1) * w5 < end; k++) { double d = Db(Pow(s + k * w5, s + (k + 1) * w5)); if (double.IsNaN(t20) && d < m - 20) t20 = k * 0.005; if (double.IsNaN(t40) && d < m - 40) { t40 = k * 0.005; break; } }
    double c1 = Db(Pow(s + (int)(0.12 * SR), s + (int)(0.4 * SR))) - m, c2 = Db(Pow(s + (int)(0.4 * SR), Math.Min(s + (int)(1.5 * SR), end))) - m;
    return string.Format(CI, "{0,-16} bloque {1,6:F1} dB (desvio {2,4:F1})  cola temprana {3,6:F1}  cola larga {4,6:F1}  -20 dB a {5:F2} s  -40 dB a {6:F2} s  corrLR {7:F2}",
      name, m, sd, c1, c2, t20, t40, Corr(s, Math.Min(s + (int)(1.5 * SR), end))); }
  // Envolvente de un tramo en ventanas de ms milisegundos (para mirar la forma de una ráfaga o una cola).
  public static string Env(string wav, double t0, double t1, double ms) {
    Load(wav); int w = (int)(SR * ms / 1000); var sb = new StringBuilder();
    for (int s = (int)(t0 * SR); s + w < Math.Min((int)(t1 * SR), L.Length); s += w) sb.AppendLine(string.Format(CI, "{0:F3} {1:F1}", s / (double)SR, Db(Pow(s, s + w))));
    return sb.ToString(); }
}
public static class AudioPeriod {
  // Período dominante de una ráfaga (autocorrelación de la envolvente en ventanas de 1 ms, entre 40 y 200 ms).
  public static string Run(string wav, double t0, double t1) {
    var e = AudioAna.Env(wav, t0, t1, 1).Split('\n').Where(s => s.Trim().Length > 0).Select(s => double.Parse(s.Split(' ')[1], CultureInfo.InvariantCulture)).Select(d => Math.Pow(10, d / 20)).ToArray();
    double m = e.Average(); for (int i = 0; i < e.Length; i++) e[i] -= m;
    double best = -1e9; int bl = 0; var sb = new StringBuilder();
    for (int lag = 40; lag <= 200; lag++) { double s = 0; for (int i = 0; i + lag < e.Length; i++) s += e[i] * e[i + lag]; if (s > best) { best = s; bl = lag; } }
    sb.Append(string.Format(CultureInfo.InvariantCulture, "{0:F2}-{1:F2} s: periodo {2} ms ({3:F0} rpm)", t0, t1, bl, 60000.0 / bl));
    return sb.ToString(); } }
