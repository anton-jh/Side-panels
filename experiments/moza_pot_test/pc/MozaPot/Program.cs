// Moza pot test - PC side.
//
// Reads "<hall position> <range pot> <hall raw>" lines from the Arduino over serial and steers
// the wheel base with a DirectInput "spring" force-feedback effect. The spring's centre
// (Offset) is moved to where the knob says, and the base's own firmware pulls the wheel there.
//
// The steering knob is a 360-degree hall sensor that turns forever. Only its movement is used:
// each turn of the knob moves the wheel 2 / RangeTurns of the way from full left to full right.
// The range pot sets RangeTurns, 1..10 knob turns from full left to full right.
//
// The wheel always uses 100 % of its range: spring Offset -10000..+10000 = +-half of the
// rotation angle set in Moza Pit House. Turning the knob past full lock does nothing (the wheel
// stays at the end), and turning back moves the wheel again right away, so the knob never
// needs to be "unwound". "Centre" puts the wheel back in the middle.
//
// Hand mode: when the knob has been still for "Let go after ms" and the wheel has caught up,
// the spring and damper are turned off and the wheel can be turned by hand. The next knob
// movement takes over again from wherever the wheel is then (read from its X axis), so the
// wheel doesn't jump back. The app also starts in hand mode, so pressing Start doesn't move
// the wheel.
//
// Knobs:
//  - Spring:     how hard the wheel is pulled to the target.
//  - Damping:    a DirectInput "damper" effect (force against wheel speed), adds to Pit House's.
//  - Max speed:  limits how fast the target may move, so fast flicks become ramps (less overshoot).
//  - Max accel:  limits how fast the target's speed may change. Without it the target goes from
//                standing still to full speed at once, and the wheel (a spring pulling a heavy
//                rim) lags behind and then shoots ahead to catch up before it settles at that
//                speed. Easing the speed in and out lets the wheel follow without that surge.
//  - Smoothing:  low-pass on the target, so it moves continuously instead of in steps.
//  - Deadband:   no spring force within this distance of the target (stops buzzing/hunting there).
//
// The FFB updates run on their own thread at ~250 Hz; the UI only shows values and reads settings.

using System.Diagnostics;
using System.IO.Ports;
using System.Runtime.InteropServices;
using SharpDX.DirectInput;

internal static class Program
{
    [STAThread]
    private static void Main()
    {
        Application.EnableVisualStyles();
        Application.SetCompatibleTextRenderingDefault(false);
        Application.Run(new MainForm());
    }
}

internal sealed class MainForm : Form
{
    private const int PotMax = 16368;        // range pot full scale, must match the sketch (16 x 1023)
    private const int HallPerTurn = 16384;   // hall position units per knob turn, must match the sketch
    private const double MinTurns = 1, MaxTurns = 10; // range pot: knob turns from full left to full right
    // The knob may go this far (in knob turns) past full lock before it stops counting. Without
    // it, sensor noise at the end stop would ratchet the wheel slowly away from full lock.
    private const double EndMarginTurns = 1.0 / 128;
    // The knob counts as moved (takes the wheel / keeps it) once it has turned this far.
    // Smaller movements are sensor noise as far as hand mode is concerned.
    private const long KnobMoveThreshold = HallPerTurn / 256; // ~1.4 degrees of knob
    private const int UpdateSleepMs = 4; // FFB thread period, ~250 Hz

    private readonly ComboBox _portBox = new() { DropDownStyle = ComboBoxStyle.DropDownList, Width = 120 };
    private readonly Button _startButton = new() { Text = "Start", Width = 80 };
    private readonly Button _centreButton = new() { Text = "Centre", Width = 80 };
    private readonly CheckBox _reverseBox = new() { Text = "Reverse knob", AutoSize = true, Margin = new Padding(12, 6, 3, 0) };
    private readonly NumericUpDown _strengthBox = new() { Minimum = 0, Maximum = 10000, Value = 4000, Increment = 500, Width = 70 };
    private readonly NumericUpDown _dampingBox = new() { Minimum = 0, Maximum = 10000, Value = 3000, Increment = 500, Width = 70 };
    private readonly NumericUpDown _speedBox = new() { Minimum = 0, Maximum = 5000, Value = 150, Increment = 25, Width = 70 };
    private readonly NumericUpDown _accelBox = new() { Minimum = 0, Maximum = 50000, Value = 600, Increment = 100, Width = 70 };
    private readonly NumericUpDown _smoothBox = new() { Minimum = 0, Maximum = 500, Value = 40, Increment = 10, Width = 60 };
    private readonly NumericUpDown _deadbandBox = new() { Minimum = 0, Maximum = 1000, Value = 0, Increment = 10, Width = 60 };
    private readonly NumericUpDown _releaseBox = new() { Minimum = 0, Maximum = 10000, Value = 500, Increment = 100, Width = 70 };
    private readonly Label _status = new() { AutoSize = true, Font = new Font(FontFamily.GenericMonospace, 10) };
    private readonly System.Windows.Forms.Timer _uiTimer = new() { Interval = 50 };

    private SerialPort? _serial;
    private DirectInput? _di;
    private Joystick? _joy;
    private Effect? _spring;
    private EffectParameters? _springParams;
    private ConditionSet? _springCondition;
    private Effect? _damper;
    private EffectParameters? _damperParams;
    private ConditionSet? _damperCondition;
    private string _deviceName = "";

    private Thread? _worker;
    private volatile bool _running;

    // Serial thread only.
    private long _lastHall;
    private bool _hasHall;               // false until the first hall position arrives
    private bool _skipLine;              // the first line after opening the port can be cut off

    // Serial thread -> FFB/UI threads.
    private volatile int _rangePot = -1; // latest range pot value, -1 = nothing yet
    private volatile int _hallRaw = -1;
    private long _hallShown;             // latest hall position (Interlocked)

    // Knob state, all under _knobLock. Written by the serial thread, the FFB thread (letting go)
    // and the Centre button.
    private readonly object _knobLock = new();
    private double _knob;                // -1 = full left, +1 = full right (a little more = past
                                         // the end, see EndMarginTurns)
    private bool _handMode = true;       // true = spring off, the wheel is free to turn by hand
    private bool _resyncFilters;         // tells the FFB thread to restart its ramp at the wheel
    private long _anchorHall;            // hall position at the last real knob movement
    private long _lastActivityMs;        // Environment.TickCount64 of the last real knob movement

    // UI thread -> serial/FFB threads (copied from the boxes by the UI timer).
    private volatile int _setStrength, _setDamping, _setSpeed, _setAccel, _setSmoothMs, _setDeadband, _setReleaseMs;
    private volatile bool _setReverse;

    // FFB thread -> UI thread.
    private volatile int _shownTarget, _shownOffset;
    private volatile int _shownWheel = -1;   // wheel X axis, 0..65535; also used to take over from the hand
    private volatile bool _shownHandMode = true;
    private volatile string? _error;

    public MainForm()
    {
        Text = "Moza pot test";
        Width = 760;
        Height = 340;

        var top = new FlowLayoutPanel { Dock = DockStyle.Top, Height = 40, Padding = new Padding(6) };
        top.Controls.Add(MakeLabel("Arduino port:", 3));
        top.Controls.Add(_portBox);
        top.Controls.Add(_startButton);
        top.Controls.Add(_centreButton);
        top.Controls.Add(_reverseBox);

        var second = new FlowLayoutPanel { Dock = DockStyle.Top, Height = 40, Padding = new Padding(6) };
        second.Controls.Add(MakeLabel("Spring:", 3));
        second.Controls.Add(_strengthBox);
        second.Controls.Add(MakeLabel("Damping:", 12));
        second.Controls.Add(_dampingBox);
        second.Controls.Add(MakeLabel("Deadband:", 12));
        second.Controls.Add(_deadbandBox);
        second.Controls.Add(MakeLabel("Let go after ms (0 = never):", 12));
        second.Controls.Add(_releaseBox);

        var third = new FlowLayoutPanel { Dock = DockStyle.Top, Height = 40, Padding = new Padding(6) };
        third.Controls.Add(MakeLabel("Max speed %/s (0 = off):", 3));
        third.Controls.Add(_speedBox);
        third.Controls.Add(MakeLabel("Max accel %/s² (0 = off):", 12));
        third.Controls.Add(_accelBox);
        third.Controls.Add(MakeLabel("Smoothing ms:", 12));
        third.Controls.Add(_smoothBox);

        _status.Location = new Point(12, 130);
        Controls.Add(_status);
        Controls.Add(third);
        Controls.Add(second);
        Controls.Add(top);

        _portBox.Items.AddRange(SerialPort.GetPortNames().OrderBy(p => p).ToArray<object>());
        if (_portBox.Items.Count > 0) _portBox.SelectedIndex = _portBox.Items.Count - 1; // Arduino is usually the newest port

        _startButton.Click += (_, _) => Start();
        _centreButton.Click += (_, _) =>
        {
            lock (_knobLock)
            {
                _knob = 0;
                _handMode = false;
                _resyncFilters = true;
                _lastActivityMs = Environment.TickCount64;
            }
        };
        _uiTimer.Tick += (_, _) => { PublishSettings(); ShowStatus(); };
        FormClosing += (_, _) => Shutdown();
        _status.Text = "Pick the Arduino's COM port and press Start.\nKeep your hands off the wheel - it will move by itself.";
    }

    private static Label MakeLabel(string text, int leftMargin) =>
        new() { Text = text, AutoSize = true, Margin = new Padding(leftMargin, 7, 3, 0) };

    private void PublishSettings()
    {
        _setReverse = _reverseBox.Checked;
        _setReleaseMs = (int)_releaseBox.Value;
        _setStrength = (int)_strengthBox.Value;
        _setDamping = (int)_dampingBox.Value;
        _setSpeed = (int)_speedBox.Value;
        _setAccel = (int)_accelBox.Value;
        _setSmoothMs = (int)_smoothBox.Value;
        _setDeadband = (int)_deadbandBox.Value;
    }

    private void Start()
    {
        if (_portBox.SelectedItem is not string port) { MessageBox.Show("No COM port selected."); return; }

        try
        {
            PublishSettings();
            lock (_knobLock) { _knob = 0; _handMode = true; }
            _shownWheel = -1;
            _hasHall = false;
            _skipLine = true;
            OpenWheel();
            _serial = new SerialPort(port, 115200) { NewLine = "\n", ReadTimeout = 500 };
            _serial.DataReceived += OnSerialData;
            _serial.Open();
        }
        catch (Exception ex)
        {
            Shutdown();
            MessageBox.Show(ex.Message, "Start failed");
            return;
        }

        _startButton.Enabled = false;
        _portBox.Enabled = false;
        _running = true;
        _worker = new Thread(WorkerLoop) { IsBackground = true, Name = "FFB", Priority = ThreadPriority.AboveNormal };
        _worker.Start();
        _uiTimer.Start();
    }

    private void OpenWheel()
    {
        _di = new DirectInput();
        var devices = _di.GetDevices(DeviceClass.GameControl, DeviceEnumerationFlags.ForceFeedback | DeviceEnumerationFlags.AttachedOnly);
        var dev = devices.FirstOrDefault(d => d.ProductName.Contains("MOZA", StringComparison.OrdinalIgnoreCase))
                  ?? devices.FirstOrDefault()
                  ?? throw new InvalidOperationException("No force-feedback game controller found.");
        _deviceName = dev.ProductName;

        _joy = new Joystick(_di, dev.InstanceGuid);
        // FFB needs exclusive access; Background lets it keep working when this window isn't focused.
        _joy.SetCooperativeLevel(Handle, CooperativeLevel.Exclusive | CooperativeLevel.Background);
        _joy.Properties.AutoCenter = false;
        _joy.Acquire();

        (_spring, _springParams, _springCondition) = CreateConditionEffect(EffectGuid.Spring, _setStrength);
        (_damper, _damperParams, _damperCondition) = CreateConditionEffect(EffectGuid.Damper, _setDamping);
    }

    // Spring and damper are both "condition" effects: same parameter layout, different meaning
    // (spring: force against position error, damper: force against speed).
    private (Effect, EffectParameters, ConditionSet) CreateConditionEffect(Guid type, int coefficient)
    {
        var condition = new ConditionSet
        {
            Conditions = new[]
            {
                new Condition
                {
                    Offset = 0,
                    PositiveCoefficient = coefficient,
                    NegativeCoefficient = coefficient,
                    PositiveSaturation = 10000,
                    NegativeSaturation = 10000,
                    DeadBand = 0,
                },
            },
        };

        var parameters = new EffectParameters
        {
            Duration = -1,                 // INFINITE
            Flags = EffectFlags.Cartesian | EffectFlags.ObjectOffsets,
            Gain = 10000,
            SamplePeriod = 0,
            StartDelay = 0,
            TriggerButton = -1,            // no trigger button
            TriggerRepeatInterval = 0,
            Parameters = condition,
        };
        parameters.SetAxes(new[] { (int)JoystickOffset.X }, new[] { 0 }); // steering = X axis

        var effect = new Effect(_joy!, type, parameters);
        effect.Start();
        return (effect, parameters, condition);
    }

    private void OnSerialData(object sender, SerialDataReceivedEventArgs e)
    {
        try
        {
            while (_serial is { IsOpen: true } s && s.BytesToRead > 0)
            {
                var parts = s.ReadLine().Split(' ', StringSplitOptions.RemoveEmptyEntries | StringSplitOptions.TrimEntries);
                if (parts.Length != 3
                    || !long.TryParse(parts[0], out var hall)
                    || !int.TryParse(parts[1], out var range) || range < 0 || range > PotMax
                    || !int.TryParse(parts[2], out var raw)) continue;
                if (_skipLine) { _skipLine = false; continue; }

                _rangePot = range;
                _hallRaw = raw;
                Interlocked.Exchange(ref _hallShown, hall);
                MoveKnob(hall, RangeTurns(range));
            }
        }
        catch (TimeoutException) { }        // partial line, the rest comes next time
        catch (InvalidOperationException) { } // port closed while reading
        catch (IOException) { }
    }

    // Range pot 0..PotMax -> MinTurns..MaxTurns. The outer 2 % at each end count as the end
    // value, so 1 and 10 can actually be reached.
    private static double RangeTurns(int pot)
    {
        var t = Math.Clamp((pot / (double)PotMax - 0.02) / 0.96, 0, 1);
        return MinTurns + t * (MaxTurns - MinTurns);
    }

    // Adds the hall knob's movement since the last line to _knob. Only the change is used, so
    // changing the range never makes the wheel jump: it only changes how far the next turn goes.
    // In hand mode, a real knob movement first sets _knob to where the wheel is now.
    private void MoveKnob(long hall, double rangeTurns)
    {
        var delta = hall - _lastHall;
        // Half a turn in 5 ms is not a hand: the Arduino restarted or a line got mangled.
        var resync = !_hasHall || Math.Abs(delta) > HallPerTurn / 2;
        _lastHall = hall;
        _hasHall = true;

        // Hall units -> knob units (2 = full left to full right).
        var scale = (_setReverse ? -2.0 : 2.0) / (rangeTurns * HallPerTurn);
        var limit = 1 + 2 * EndMarginTurns / rangeTurns;

        lock (_knobLock)
        {
            if (resync) { _anchorHall = hall; return; }
            var moved = Math.Abs(hall - _anchorHall) >= KnobMoveThreshold;

            if (_handMode)
            {
                if (!moved) return;                // noise, or the knob is just sitting there
                var wheel = _shownWheel;
                if (wheel < 0) return;             // no wheel reading yet
                // Take over from the wheel's position, plus the bit the knob has turned since.
                _knob = Math.Clamp(WheelToKnob(wheel) + (hall - _anchorHall) * scale, -limit, limit);
                _handMode = false;
                _resyncFilters = true;
            }
            else
            {
                _knob = Math.Clamp(_knob + delta * scale, -limit, limit);
            }

            if (moved)
            {
                _anchorHall = hall;
                _lastActivityMs = Environment.TickCount64;
            }
        }
    }

    // Wheel X axis 0..65535 -> -1..+1, the same scale as _knob.
    private static double WheelToKnob(int wheelX) => (wheelX - 32767.5) / 32767.5;

    [DllImport("winmm.dll")] private static extern uint timeBeginPeriod(uint ms);
    [DllImport("winmm.dll")] private static extern uint timeEndPeriod(uint ms);

    private void WorkerLoop()
    {
        timeBeginPeriod(1); // lets Thread.Sleep(4) actually sleep ~4 ms instead of ~15.6 ms
        try
        {
            var clock = Stopwatch.StartNew();
            double commanded = 0;   // after the speed and acceleration limits
            double velocity = 0;    // of commanded, units per second
            double smoothed = 0;    // after smoothing = what the spring gets
            long settledSinceMs = 0; // when smoothed last reached the target
            int lastOffset = int.MinValue, lastStrength = -1, lastDamping = -1, lastDeadband = -1;

            while (_running)
            {
                var dt = clock.Elapsed.TotalSeconds;
                clock.Restart();

                // Where the knob wants the wheel.
                double knob;
                bool handMode, resyncFilters;
                long lastActivityMs;
                lock (_knobLock)
                {
                    knob = _knob;
                    handMode = _handMode;
                    resyncFilters = _resyncFilters;
                    _resyncFilters = false;
                    lastActivityMs = _lastActivityMs;
                }

                var wheel = _shownWheel;
                var wheelPos = wheel < 0 ? 0 : WheelToKnob(wheel) * 10000;
                // Hand mode: nothing to follow, keep the ramp at the wheel. Taking over: start the
                // ramp at the wheel too, so the speed limit and smoothing apply from there.
                if (handMode || resyncFilters) { commanded = smoothed = wheelPos; velocity = 0; }
                var target = handMode ? wheelPos : Math.Clamp(knob, -1, 1) * 10000;

                commanded = Ramp(commanded, ref velocity, target, _setSpeed * 100.0, _setAccel * 100.0, dt);

                // Smoothing: first-order low-pass with time constant Smoothing ms.
                var tau = _setSmoothMs / 1000.0;
                smoothed = tau <= 0 ? commanded : smoothed + (commanded - smoothed) * (1 - Math.Exp(-dt / tau));

                // Let go of the wheel once the knob has been still for the release time and the
                // wheel has had the same time to get to the target.
                var nowMs = Environment.TickCount64;
                if (Math.Abs(smoothed - target) > 1) settledSinceMs = nowMs;
                var releaseMs = _setReleaseMs;
                if (!handMode && releaseMs > 0
                    && nowMs - lastActivityMs >= releaseMs && nowMs - settledSinceMs >= releaseMs)
                {
                    lock (_knobLock)
                    {
                        // Skip if the knob moved (or Centre was pressed) since the snapshot above.
                        if (_lastActivityMs == lastActivityMs && !_resyncFilters) _handMode = handMode = true;
                    }
                }

                var offset = (int)Math.Round(smoothed);
                var strength = handMode ? 0 : _setStrength;
                var damping = handMode ? 0 : _setDamping;
                var deadband = _setDeadband;

                try
                {
                    if (offset != lastOffset || strength != lastStrength || deadband != lastDeadband)
                    {
                        _springCondition!.Conditions[0].Offset = offset;
                        _springCondition.Conditions[0].PositiveCoefficient = strength;
                        _springCondition.Conditions[0].NegativeCoefficient = strength;
                        _springCondition.Conditions[0].DeadBand = deadband;
                        _spring!.SetParameters(_springParams, EffectParameterFlags.TypeSpecificParameters);
                        lastOffset = offset;
                        lastStrength = strength;
                        lastDeadband = deadband;
                    }

                    if (damping != lastDamping)
                    {
                        _damperCondition!.Conditions[0].PositiveCoefficient = damping;
                        _damperCondition.Conditions[0].NegativeCoefficient = damping;
                        _damper!.SetParameters(_damperParams, EffectParameterFlags.TypeSpecificParameters);
                        lastDamping = damping;
                    }

                    _joy!.Poll();
                    _shownWheel = _joy.GetCurrentState().X; // 0..65535
                    _error = null;
                }
                catch (SharpDX.SharpDXException ex)
                {
                    _error = ex.Message;
                }

                _shownTarget = (int)Math.Round(target);
                _shownHandMode = handMode;
                _shownOffset = offset;
                Thread.Sleep(UpdateSleepMs);
            }
        }
        finally
        {
            timeEndPeriod(1);
        }
    }

    // Moves `position` towards `target` with at most `maxSpeed` (units/s) and `maxAccel`
    // (units/s^2), braking in time to stop at the target. 0 = no limit. 100 %/s = 10000 units/s
    // = centre to full lock in 1 s.
    private static double Ramp(double position, ref double velocity, double target, double maxSpeed, double maxAccel, double dt)
    {
        var error = target - position;
        if (maxAccel <= 0)
        {
            var step = maxSpeed <= 0 ? error : Math.Clamp(error, -maxSpeed * dt, maxSpeed * dt);
            velocity = dt > 0 ? step / dt : 0;
            return position + step;
        }

        // The fastest speed from which we can still brake to a stop at the target (the plain
        // sqrt(2 * a * distance), corrected for working in steps of dt so it doesn't overshoot).
        var dv = maxAccel * dt;
        var wanted = Math.Sign(error) * (Math.Sqrt(dv * dv / 4 + 2 * maxAccel * Math.Abs(error)) - dv / 2);
        if (maxSpeed > 0) wanted = Math.Clamp(wanted, -maxSpeed, maxSpeed);
        velocity += Math.Clamp(wanted - velocity, -dv, dv);

        // Close enough to stop this step: land exactly on the target instead of dithering around it.
        if (Math.Abs(error) <= dv * dt && Math.Abs(velocity) <= dv)
        {
            velocity = 0;
            return target;
        }
        return position + velocity * dt;
    }

    private void ShowStatus()
    {
        var range = _rangePot;
        var wheel = _shownWheel;
        _status.Text =
            $"Device : {_deviceName}\n" +
            $"Mode   : {(_shownHandMode ? "hand (spring off, turn the knob to take over)" : "knob")}\n" +
            (range < 0
                ? "Knob   : (no data yet)\n"
                : $"Knob   : {Interlocked.Read(ref _hallShown) / (double)HallPerTurn,8:0.000} turns  (raw {_hallRaw,4}, 0..1023)\n" +
                  $"Range  : {RangeTurns(range),6:0.0} turns full left to full right  (pot {range})\n") +
            $"Target : {_shownTarget,6}  (-10000..10000)\n" +
            $"Spring : {_shownOffset,6}  (after speed limit + smoothing)\n" +
            $"Wheel X: {(wheel < 0 ? "     ?" : ((wheel - 32767.5) / 3.27675).ToString("0").PadLeft(6))}  (same scale)" +
            (_error is { } err ? $"\nFFB error: {err}" : "");
    }

    private void Shutdown()
    {
        _uiTimer.Stop();
        _running = false;
        _worker?.Join(1000);
        _worker = null;

        try { _serial?.Close(); } catch { }
        _serial?.Dispose();
        _serial = null;

        foreach (var effect in new[] { _spring, _damper })
        {
            try { effect?.Stop(); } catch { }
            effect?.Dispose();
        }
        _spring = null;
        _damper = null;

        try { _joy?.Unacquire(); } catch { }
        _joy?.Dispose();
        _joy = null;

        _di?.Dispose();
        _di = null;
    }
}
