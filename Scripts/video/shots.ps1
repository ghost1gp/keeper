param([string]$Wav, $Thr = -30, $Jmp = 6)
Add-Type -TypeDefinition @"
using System; using System.IO; using System.Collections.Generic; using System.Globalization;
public static class Shots {
  public static string Run(string path, double THR, double JMP) {
    var ci = CultureInfo.InvariantCulture;
    var b = File.ReadAllBytes(path);
    int p = 12, ch = 2, sr = 44100, bits = 16, dataOff = 0, dataLen = 0;
    while (p + 8 <= b.Length) { string id = System.Text.Encoding.ASCII.GetString(b, p, 4); int len = BitConverter.ToInt32(b, p + 4);
      if (id == "fmt ") { ch = BitConverter.ToInt16(b, p + 10); sr = BitConverter.ToInt32(b, p + 12); bits = BitConverter.ToInt16(b, p + 22); }
      if (id == "data") { dataOff = p + 8; dataLen = Math.Min(len, b.Length - dataOff); break; } p += 8 + len; }
    int bps = bits / 8, frames = dataLen / (bps * ch), win = sr / 200;
    var env = new List<double>();
    for (int f = 0; f + win <= frames; f += win) { double s = 0; for (int i = 0; i < win; i++) { int o = dataOff + (f + i) * bps * ch; double v = bits == 16 ? BitConverter.ToInt16(b, o) / 32768.0 : BitConverter.ToSingle(b, o); s += v * v; } env.Add(10 * Math.Log10(s / win + 1e-12)); }
    var sb = new System.Text.StringBuilder();
    var srt = env.ToArray(); Array.Sort(srt);
    sb.AppendLine(string.Format(ci, "# sr {0} ch {1} bits {2} dur {3:F2} p50 {4:F1} p90 {5:F1} p99 {6:F1} max {7:F1}", sr, ch, bits, frames / (double)sr, srt[srt.Length/2], srt[srt.Length*9/10], srt[srt.Length*99/100], srt[srt.Length-1]));
    double last = -1; int n = 0;
    for (int i = 4; i < env.Count; i++) { double prev = Math.Max(Math.Max(env[i-2], env[i-3]), env[i-4]); double t = i * 0.005;
      if (env[i] > THR && env[i] - prev > JMP && t - last > 0.05) { sb.AppendLine(string.Format(ci, "{0:F3} {1:F1}", t, env[i])); last = t; n++; } }
    sb.AppendLine("# shots " + n); return sb.ToString(); } }
"@
[Shots]::Run($Wav, [double]$Thr, [double]$Jmp)
