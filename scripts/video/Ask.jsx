// The "Ask your notes" video. Words and voice come from ai-narration.json, pictures from record_ai.py.
// Build it with:  python scripts/video/build.py --ai
import React from 'react';
import {AbsoluteFill, Audio, Composition, Img, Sequence, interpolate, registerRoot, spring, staticFile,
  useCurrentFrame, useVideoConfig, Easing} from 'remotion';
import script from '../public/ai-narration.json';
import recorded from '../public/ai/scenes.json';

const FPS = 30;
const TEAL = '#1f8f80', DEEP = '#0c4a43', INK = '#14222b', CREAM = '#fff9e3', NOTE = '#ffe77a';
const FONT = '"Segoe UI Variable Display", "Segoe UI", sans-serif';
const LEAD = 9, TAIL = 20; // frames of quiet before and after each sentence

const lengths = script.scenes.map((s) => Math.round(s.seconds * FPS) + LEAD + TAIL + (s.id === 'ai-end' ? 45 : 0));
const starts = lengths.map((_, i) => lengths.slice(0, i).reduce((a, b) => a + b, 0));
const TOTAL = lengths.reduce((a, b) => a + b, 0);

const ease = {easing: Easing.bezier(0.22, 1, 0.36, 1), extrapolateLeft: 'clamp', extrapolateRight: 'clamp'};
const glide = {easing: Easing.inOut(Easing.cubic), extrapolateLeft: 'clamp', extrapolateRight: 'clamp'};

const useIn = (delay = 0, damping = 16) => {
  const frame = useCurrentFrame();
  const {fps} = useVideoConfig();
  return spring({frame: frame - delay, fps, config: {damping, mass: 0.8}});
};

const Backdrop = ({dark}) => {
  const f = useCurrentFrame();
  const blob = (x, y, size, colour, speed) => (
    <div style={{position: 'absolute', left: x + Math.sin(f / speed) * 60, top: y + Math.cos(f / speed) * 45,
      width: size, height: size, borderRadius: '50%', background: colour, filter: 'blur(90px)'}} />
  );
  return (
    <AbsoluteFill style={{background: dark ? `linear-gradient(135deg,#0d1a20,#10302c)` : `linear-gradient(135deg,${CREAM},#dff3ee)`}}>
      {blob(-180, -200, 760, dark ? '#134e46' : '#9fe0d3', 80)}
      {blob(1300, 520, 800, dark ? '#3b3514' : NOTE, 95)}
    </AbsoluteFill>
  );
};

const Heading = ({title, sub, dark}) => {
  const a = useIn(2), b = useIn(9);
  return (
    <div style={{position: 'absolute', top: 38, width: '100%', textAlign: 'center', fontFamily: FONT}}>
      <div style={{fontSize: 64, fontWeight: 700, letterSpacing: -1.5, color: dark ? '#fff' : INK,
        opacity: a, transform: `translateY(${(1 - a) * 34}px)`}}>{title}</div>
      <div style={{fontSize: 30, marginTop: 2, color: dark ? '#9fe0d3' : TEAL, fontWeight: 600,
        opacity: b, transform: `translateY(${(1 - b) * 24}px)`}}>{sub}</div>
    </div>
  );
};

// The words being spoken, a phrase at a time, for people watching without sound.
const Caption = ({text, seconds}) => {
  const f = useCurrentFrame();
  const phrases = text.match(/[^.?!,]+[.?!,]?/g).reduce((list, piece) => {
    const last = list[list.length - 1];
    if (last && (last + piece).length < 62) list[list.length - 1] = last + piece;
    else list.push(piece);
    return list;
  }, []);
  const total = phrases.join('').length;
  let at = LEAD, shown = phrases[phrases.length - 1];
  for (const phrase of phrases) {
    at += (phrase.length / total) * seconds * FPS;
    if (f < at) { shown = phrase; break; }
  }
  return (
    <div style={{position: 'absolute', bottom: 30, width: '100%', textAlign: 'center', fontFamily: FONT}}>
      <span style={{background: 'rgba(12,30,36,.82)', color: '#fff', fontSize: 30, padding: '10px 24px', borderRadius: 14}}>
        {shown.trim()}
      </span>
    </div>
  );
};

const frameFile = (scene, index) => staticFile(`ai/${scene}/${String(index + 1).padStart(4, '0')}.png`);

// A recorded window, playing its frames, with a camera that moves from `from` to `to`.
// A camera is [left, top, width] in the picture's own pixels.
const Window = ({scene, width, from, to, playFrom = 8, playTo = 0.82, move = [0.12, 0.6], length, style}) => {
  const f = useCurrentFrame();
  const info = recorded[scene];
  const [w, h] = info.size;
  const index = Math.round(interpolate(f, [playFrom, length * playTo], [0, info.frames - 1],
    {extrapolateLeft: 'clamp', extrapolateRight: 'clamp'}));
  const start = from || [0, 0, w], end = to || start;
  const t = interpolate(f, [length * move[0], length * move[1]], [0, 1], glide);
  const cam = start.map((v, i) => v + (end[i] - v) * t);
  const scale = width / cam[2];
  const inn = useIn(4, 18);
  return (
    <div style={{width, height: width * h / w, overflow: 'hidden', borderRadius: 18, background: '#fff',
      boxShadow: '0 40px 90px rgba(8,45,50,.35), 0 0 0 1px rgba(0,0,0,.08)', opacity: inn,
      transform: `translateY(${(1 - inn) * 120}px) scale(${0.94 + inn * 0.06})`, position: 'relative', ...style}}>
      <Img src={frameFile(scene, index)} style={{position: 'absolute', width: w * scale, height: h * scale,
        left: -cam[0] * scale, top: -cam[1] * scale}} />
    </div>
  );
};

const Centre = ({children, top = 190}) => (
  <div style={{position: 'absolute', top, width: '100%', display: 'flex', justifyContent: 'center'}}>{children}</div>
);

const Card = () => {
  const logo = useIn(4, 10), a = useIn(14), b = useIn(22), c = useIn(34);
  return (
    <AbsoluteFill style={{background: `radial-gradient(circle at 50% 35%, ${TEAL}, ${DEEP})`, fontFamily: FONT}}>
      <div style={{position: 'absolute', top: 160, width: '100%', textAlign: 'center'}}>
        <Img src={staticFile('logo.png')} style={{width: 260, transform: `scale(${logo})`}} />
        <div style={{fontSize: 100, fontWeight: 800, color: '#fff', letterSpacing: -2, marginTop: 20, opacity: a}}>Ask your notes</div>
        <div style={{fontSize: 42, color: CREAM, marginTop: 8, opacity: b}}>Optional download. Noted is free and open source.</div>
        <div style={{display: 'inline-block', marginTop: 46, padding: '18px 44px', borderRadius: 60, background: NOTE,
          color: INK, fontSize: 40, fontWeight: 700, transform: `scale(${c})`}}>github.com/Apofisy/Noted</div>
      </div>
    </AbsoluteFill>
  );
};

const Tick = ({t, i}) => {
  const a = useIn(16 + i * 40);
  return (
    <div style={{position: 'absolute', left: 560, top: 300 + i * 135, fontSize: 56, color: INK, opacity: a,
      transform: `translateX(${(1 - a) * 160}px)`, display: 'flex', alignItems: 'center', gap: 30}}>
      <span style={{width: 76, height: 76, borderRadius: '50%', background: TEAL, color: '#fff', display: 'flex',
        alignItems: 'center', justifyContent: 'center', fontSize: 44}}>✓</span>{t}
    </div>
  );
};

const Body = ({id, length}) => {
  switch (id) {
    case 'ai-intro': return <Centre><Window scene="start" width={840} length={length} /></Centre>;
    case 'ai-ask': return <Centre><Window scene="ask" width={840} length={length} playTo={0.62} /></Centre>;
    case 'ai-open': return <Centre><Window scene="open" width={1300} length={length} playTo={0.5} from={[0, 0, 1586]} to={[330, 190, 1256]} move={[0.3, 0.7]} /></Centre>;
    case 'ai-picture': {
      const cut = Math.round(length * 0.42);
      return (
        <>
          <Sequence durationInFrames={cut}>
            <Centre><Window scene="invoice" width={1300} length={cut} from={[0, 0, 1586]} to={[340, 190, 1000]} move={[0.1, 0.8]} /></Centre>
          </Sequence>
          <Sequence from={cut}>
            <Centre><Window scene="picture" width={840} length={length - cut} playTo={0.7} /></Centre>
          </Sequence>
        </>
      );
    }
    case 'ai-private': return (
      <AbsoluteFill style={{fontFamily: FONT}}>
        {['Runs on your own PC', 'No account, no cloud', 'Questions and notes are not sent', 'Locked notes are left out'].map((t, i) => <Tick key={t} t={t} i={i} />)}
      </AbsoluteFill>
    );
    case 'ai-end': return <Card />;
    default: return null;
  }
};

const Scene = ({scene, length}) => {
  const f = useCurrentFrame();
  const fade = interpolate(f, [0, 9], [0, 1], {extrapolateRight: 'clamp'});
  return (
    <AbsoluteFill style={{opacity: scene.id === 'ai-intro' ? 1 : fade}}>
      <Backdrop />
      <Body id={scene.id} length={length} />
      {scene.id !== 'ai-end' && <Heading title={scene.title} sub={scene.sub} />}
      {f < length && <Caption text={scene.say} seconds={scene.seconds} />}
      <Sequence from={LEAD}><Audio src={staticFile(`voice/${scene.id}.wav`)} /></Sequence>
    </AbsoluteFill>
  );
};

// The music is soft under the voice and comes up in the gaps and at the end.
const musicVolume = (f) => {
  let speaking = 0;
  script.scenes.forEach((s, i) => {
    const from = starts[i] + LEAD, to = from + s.seconds * FPS;
    speaking = Math.max(speaking, interpolate(f, [from - 10, from, to, to + 12], [0, 1, 1, 0],
      {extrapolateLeft: 'clamp', extrapolateRight: 'clamp'}));
  });
  const edges = interpolate(f, [0, 20, TOTAL - 60, TOTAL - 2], [0, 1, 1, 0], {extrapolateLeft: 'clamp', extrapolateRight: 'clamp'});
  return edges * (0.34 - 0.23 * speaking);
};

const Ask = () => (
  <AbsoluteFill style={{background: DEEP}}>
    {script.scenes.map((scene, i) => (
      // each scene stays a moment under the next one, so the change is a soft dissolve
      <Sequence key={scene.id} from={starts[i]} durationInFrames={lengths[i] + 9}>
        <Scene scene={scene} length={lengths[i]} />
      </Sequence>
    ))}
    <Audio src={staticFile('music/music.wav')} loop volume={musicVolume} />
  </AbsoluteFill>
);

registerRoot(() => <Composition id="Ask" component={Ask} durationInFrames={TOTAL} fps={FPS} width={1920} height={1080} />);
