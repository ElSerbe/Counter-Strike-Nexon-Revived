// Which way the match packets take to another PC. Two players who both have Steam always went through Steam, also when Steam sent
// their packets round by one of its relays while a direct link between the same two PCs was open; players living near each other
// had a high ping. During a match both ways are now measured twice a second, and the packets take the faster one.
using System;
using System.Collections.Concurrent;
using System.Diagnostics;
using System.Runtime.InteropServices;

namespace SteamBridge
{
    // the round trip and the losses of one way, from small packets the other PC sends back
    class PathMeter
    {
        const double Stale = 2.5; // seconds without an answer: this way isn't used
        double ms = -1, loss;
        bool waiting;
        long answered;

        static double Since(long t) => (Stopwatch.GetTimestamp() - t) / (double)Stopwatch.Frequency;

        // a new one goes out: its payload
        public byte[] Next()
        {
            lock (this)
            {
                loss = loss * 0.9 + (waiting ? 0.1 : 0);
                waiting = true;
                return BitConverter.GetBytes(Stopwatch.GetTimestamp());
            }
        }

        public void Answer(long sent)
        {
            double took = Since(sent) * 1000;
            if (took < 0 || took > 5000)
                return;
            lock (this)
            {
                ms = Alive ? ms * 0.8 + took * 0.2 : took;
                waiting = false;
                answered = Stopwatch.GetTimestamp();
            }
        }

        public bool Alive => ms >= 0 && answered != 0 && Since(answered) < Stale;
        // no answer for a moment: it may have just stopped working
        public bool Quiet => !Alive || Since(answered) > 0.8;
        public double Ms { get { lock (this) return Alive ? ms : -1; } }
        // what's compared: a way that loses one packet in ten counts as 30 ms slower. -1: no answers
        public double Score { get { lock (this) return Alive ? ms + loss * 300 : -1; } }
    }

    // a player in this PC's match, or the host of the one this PC plays in
    class MatchPath
    {
        const double Better = 10; // ms: less than this isn't worth changing for
        public readonly PathMeter Steam = new PathMeter();
        public DateTime LastPacket, Began = DateTime.UtcNow, NextEcho;
        public volatile bool Direct;

        // direct: the direct link's score (-1: none, or their version doesn't answer). True when the way changed
        public bool Choose(double direct, DateTime now)
        {
            double steam = Steam.Score;
            bool use = Direct;
            if (direct < 0)
                use = false;
            else if (steam < 0)
                use = Direct || (now - Began).TotalSeconds > 3; // Steam's first answer may still be coming
            else if (direct < steam - Better)
                use = true;
            else if (direct > steam + Better)
                use = false;
            if (use == Direct)
                return false;
            Direct = use;
            return true;
        }
    }

    // Windows wakes a waiting program every 15.6 ms unless asked for more: each packet waited for that in both PCs
    static class FineTimer
    {
        [DllImport("winmm")] static extern uint timeBeginPeriod(uint ms);
        [DllImport("winmm")] static extern uint timeEndPeriod(uint ms);
        static bool on;
        public static void Set(bool want)
        {
            if (want == on)
                return;
            on = want;
            try { if (want) timeBeginPeriod(1); else timeEndPeriod(1); } catch { }
        }
    }
}
