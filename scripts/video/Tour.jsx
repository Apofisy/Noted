// The tour video. Words and voice come from narration.json, pictures from record.py.
// Build it with:  python scripts/video/build.py
import React from 'react';
import {AbsoluteFill, Audio, Composition, Img, Sequence, interpolate, registerRoot, spring, staticFile,
  useCurrentFrame, useVideoConfig, Easing} from 'remotion';
import {Hunting, Found} from './Students';
import script from '../public/narration.json';
import tour from '../public/rec/scenes.json';
import asked from '../public/ai/scenes.json';

// the "Ask your notes" pictures are recorded by record_ai.py and kept apart, under ai/
const recorded = {...tour, ...Object.fromEntries(Object.entries(asked).map(([k, v]) => [`ai/${k}`, v]))};

const FPS = 30;
const TEAL = '#1f8f80', DEEP = '#0c4a43', INK = '#14222b', CREAM = '#fff9e3', NOTE = '#ffe77a';
const FONT = '"Segoe UI Variable Display", "Segoe UI", sans-serif';
const LEAD = 7, TAIL = 17; // frames of quiet before and after each sentence

const lengths = script.scenes.map((s) => Math.round(s.seconds * FPS) + LEAD + TAIL + (s.id === 'intro' || s.id === 'end' || s.id === 'found' ? 30 : 0));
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

const frameFile = (scene, index) => staticFile(`${scene.startsWith('ai/') ? '' : 'rec/'}${scene}/${String(index + 1).padStart(4, '0')}.png`);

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

const Sticky = ({x, y, size, angle, colour, delay, children}) => {
  const a = useIn(delay, 11);
  const f = useCurrentFrame();
  return (
    <div style={{position: 'absolute', left: x, top: y + Math.sin((f + delay * 9) / 38) * 9, width: size, height: size,
      background: colour, transform: `rotate(${angle}deg) scale(${a})`, boxShadow: '0 24px 40px rgba(0,0,0,.22)',
      display: 'flex', alignItems: 'center', justifyContent: 'center', textAlign: 'center', padding: 14,
      fontFamily: '"Segoe Print", cursive', fontSize: size / 8.6, color: INK}}>{children}</div>
  );
};

const Title = ({end}) => {
  const logo = useIn(4, 10), a = useIn(14), b = useIn(22), c = useIn(34);
  return (
    <AbsoluteFill style={{background: `radial-gradient(circle at 50% 35%, ${TEAL}, ${DEEP})`, fontFamily: FONT}}>
      <Sticky x={130} y={110} size={220} angle={-9} colour={NOTE} delay={10}>exam Friday!</Sticky>
      <Sticky x={1580} y={150} size={200} angle={8} colour="#c9f0e8" delay={16}>[✓] essay</Sticky>
      <Sticky x={190} y={720} size={190} angle={7} colour="#ffd1dc" delay={22}>cite Smith!</Sticky>
      <Sticky x={1540} y={690} size={240} angle={-6} colour={NOTE} delay={28}>idea ✨</Sticky>
      <div style={{position: 'absolute', top: 190, width: '100%', textAlign: 'center'}}>
        <Img src={staticFile('logo.png')} style={{width: 300, transform: `scale(${logo}) rotate(${(1 - logo) * -25}deg)`}} />
        <div style={{fontSize: end ? 92 : 150, fontWeight: 800, color: '#fff', letterSpacing: -3, marginTop: 10,
          opacity: a, transform: `translateY(${(1 - a) * 50}px)`}}>{end ? 'Free and open source' : 'Noted'}</div>
        <div style={{fontSize: 44, color: CREAM, opacity: b, transform: `translateY(${(1 - b) * 30}px)`}}>
          {end ? 'Download Noted for Windows' : 'Sticky notes and a notebook for your studies'}
        </div>
        {end && <div style={{display: 'inline-block', marginTop: 42, padding: '18px 44px', borderRadius: 60,
          background: NOTE, color: INK, fontSize: 40, fontWeight: 700, transform: `scale(${c})`}}>github.com/Apofisy/Noted</div>}
      </div>
    </AbsoluteFill>
  );
};

const Flow = () => (
  <AbsoluteFill style={{fontFamily: FONT}}>
    {[['Notebooks', 'Branches'], ['Sections', 'Groups'], ['Pages', 'Notes']].map((pair, i) => <FlowRow key={i} pair={pair} i={i} />)}
  </AbsoluteFill>
);
const FlowRow = ({pair, i}) => {
  const a = useIn(14 + i * 22), b = useIn(26 + i * 22, 11);
  const box = (bg) => ({width: 420, padding: '44px 0', borderRadius: 24, textAlign: 'center', fontSize: 58, background: bg,
    boxShadow: '0 22px 46px rgba(8,45,50,.18)', color: INK});
  return (
    <div style={{position: 'absolute', top: 260 + i * 205, width: '100%', display: 'flex', justifyContent: 'center', alignItems: 'center', gap: 46}}>
      <div style={{...box('#fff'), opacity: a, transform: `translateX(${(1 - a) * -300}px)`}}>{pair[0]}</div>
      <div style={{fontSize: 90, color: TEAL, transform: `scale(${b})`}}>➜</div>
      <div style={{...box(NOTE), fontWeight: 700, opacity: b, transform: `translateX(${(1 - b) * 200}px)`}}>{pair[1]}</div>
    </div>
  );
};

const Private = () => {
  const lock = useIn(8, 9);
  const f = useCurrentFrame();
  return (
    <AbsoluteFill style={{fontFamily: FONT}}>
      <div style={{position: 'absolute', left: 380, top: 290, transform: `scale(${lock}) rotate(${Math.sin(f / 25) * 2}deg)`}}>
        <svg width="420" height="520" viewBox="0 0 420 520">
          <path d="M105 250V150a105 105 0 0 1 210 0v100" fill="none" stroke={TEAL} strokeWidth="46" />
          <rect x="45" y="225" width="330" height="270" rx="44" fill={NOTE} />
          <circle cx="210" cy="330" r="36" fill={INK} /><rect x="192" y="345" width="36" height="80" rx="10" fill={INK} />
        </svg>
      </div>
      {['No account, no cloud', 'Locked notes: AES-256', 'A backup every day', 'History and Trash'].map((t, i) => <Tick key={t} t={t} i={i} />)}
    </AbsoluteFill>
  );
};
const Tick = ({t, i}) => {
  const a = useIn(18 + i * 30);
  return (
    <div style={{position: 'absolute', left: 940, top: 300 + i * 125, fontSize: 52, color: INK, opacity: a,
      transform: `translateX(${(1 - a) * 160}px)`, display: 'flex', alignItems: 'center', gap: 28}}>
      <span style={{width: 72, height: 72, borderRadius: '50%', background: TEAL, color: '#fff', display: 'flex',
        alignItems: 'center', justifyContent: 'center', fontSize: 42}}>✓</span>{t}
    </div>
  );
};

const Dark = ({length}) => {
  const f = useCurrentFrame();
  const wipe = interpolate(f, [length * 0.25, length * 0.7], [0, 100], ease);
  return (
    <Centre>
      <div style={{position: 'relative'}}>
        <Window scene="overview" width={1260} length={length} />
        <div style={{position: 'absolute', inset: 0, clipPath: `inset(0 ${100 - wipe}% 0 0)`}}>
          <Window scene="dark" width={1260} length={length} />
        </div>
      </div>
    </Centre>
  );
};

const Board = ({length}) => {
  const f = useCurrentFrame();
  const after = f > length * 0.78;
  return (
    <Centre top={after ? 190 : 205}>
      {after ? <Window scene="inserted" width={1260} length={length} from={[380, 250, 1206]} />
        : <Window scene="board" width={1500} length={length} playTo={0.75} from={[0, 0, 1442]} to={[120, 90, 1100]} />}
    </Centre>
  );
};

// Three sticky notes on a desktop get pinned, then another window opens and they stay on top of it.
const PINS = [{id: 'pin1', x: 150, y: 215, delay: 6}, {id: 'pin3', x: 290, y: 525, delay: 12}, {id: 'pin2', x: 1320, y: 225, delay: 18}];
const ZOOM = 1.18;
const PIN_AT = [0.26, 0.40, 0.54];

const PinnedNote = ({pin, on, pressed}) => {
  const a = useIn(pin.delay, 13);
  const [w, h] = recorded[pin.id].size;
  return (
    <div style={{position: 'absolute', left: pin.x, top: pin.y, width: w * ZOOM, height: h * ZOOM, opacity: a,
      transform: `translateY(${(1 - a) * -90}px) scale(${1 + (pressed ? 0.025 : 0)})`,
      boxShadow: on ? '0 34px 60px rgba(0,0,0,.45)' : '0 14px 30px rgba(0,0,0,.3)'}}>
      <Img src={frameFile(pin.id, 0)} style={{width: '100%', height: '100%'}} />
      {/* the two title-bar buttons, drawn as Noted draws them: minimise, and the push pin that turns red */}
      <svg style={{position: 'absolute', left: (w - 57) * ZOOM, top: 8 * ZOOM}} width={36 * ZOOM} height={18 * ZOOM} viewBox="0 0 36 18">
        <line x1="4" y1="12" x2="14" y2="12" stroke="#3c4043" strokeWidth="1.4" />
        <line x1="27" y1="10" x2="27" y2="15" stroke="#5f6368" strokeWidth="1.4" />
        <circle cx="27.5" cy="7.5" r="4.5" fill={on ? '#d93025' : '#80868b'} />
        <rect x="25" y="5" width="2" height="2" fill="rgba(255,255,255,.4)" />
      </svg>
    </div>
  );
};

const Pinned = ({length}) => {
  const f = useCurrentFrame();
  const points = PINS.map((p) => [p.x + (recorded[p.id].size[0] - 30) * ZOOM, p.y + 17 * ZOOM]);
  const times = PIN_AT.map((t) => length * t);
  const path = [length * 0.1, ...times.flatMap((t) => [t - 2, t + 8])];
  const xs = [960, ...points.flatMap((p) => [p[0], p[0]])], ys = [900, ...points.flatMap((p) => [p[1], p[1]])];
  const cx = interpolate(f, path, xs, glide), cy = interpolate(f, path, ys, glide);
  const work = spring({frame: f - length * 0.66, fps: FPS, config: {damping: 17}});
  return (
    <AbsoluteFill style={{top: 170, height: 910, background: `linear-gradient(150deg, ${TEAL}, ${DEEP})`, overflow: 'hidden'}}>
      <AbsoluteFill style={{top: -170, height: 1080, fontFamily: FONT}}>
        {/* some other program, opening over the desktop */}
        <div style={{position: 'absolute', left: 500, top: 260 + (1 - work) * 900, width: 940, height: 650, background: '#fff',
          borderRadius: 14, boxShadow: '0 40px 80px rgba(0,0,0,.4)', overflow: 'hidden'}}>
          <div style={{height: 52, background: '#e8ecef', fontSize: 22, color: '#4a5560', padding: '12px 22px'}}>Thesis draft: chapter 3</div>
          <div style={{padding: '44px 60px'}}>
            <div style={{height: 34, width: 420, background: '#cdd5dc', borderRadius: 8, marginBottom: 40}} />
            {[760, 800, 710, 780, 420, 0, 790, 740, 800, 530].map((w, i) => (
              <div key={i} style={{height: 16, width: w, background: '#e3e8ec', borderRadius: 8, marginBottom: 24}} />
            ))}
          </div>
        </div>
        {PINS.map((p, i) => <PinnedNote key={p.id} pin={p} on={f >= times[i]} pressed={f >= times[i] && f < times[i] + 6} />)}
        <svg style={{position: 'absolute', left: cx, top: cy, opacity: interpolate(f, [length * 0.08, length * 0.14, length * 0.62, length * 0.7], [0, 1, 1, 0])}}
          width="34" height="48" viewBox="0 0 17 24">
          <path d="M1 1v18l4.5-4.2 3 7 3.3-1.4-3-6.8H15z" fill="#fff" stroke="#000" strokeWidth="1.2" />
        </svg>
      </AbsoluteFill>
    </AbsoluteFill>
  );
};

const Body = ({id, length}) => {
  switch (id) {
    case 'hunting': return <Hunting length={length} />;
    case 'found': return <Found length={length} />;
    case 'intro': return <Title />;
    case 'end': return <Title end />;
    case 'overview': return <Centre><Window scene="overview" width={1260} length={length} to={[0, 130, 1280]} move={[0.35, 0.9]} /></Centre>;
    case 'lists': return <Centre><Window scene="lists" width={1260} length={length} from={[0, 0, 1586]} to={[570, 215, 700]} move={[0.05, 0.3]} /></Centre>;
    case 'table': {
      const grid = 0.3;
      return (
        <>
          <Centre><Window scene="table" width={1260} length={length} from={[0, 0, 1586]} to={[580, 360, 1000]} move={[0.2, 0.42]} playFrom={length * grid} /></Centre>
          <Sequence durationInFrames={Math.round(length * grid)}>
            <Centre top={340}><Window scene="tablegrid" width={460} length={length * grid} playTo={0.9} /></Centre>
          </Sequence>
        </>
      );
    }
    case 'code': return <Centre><Window scene="code" width={1040} length={length} playTo={0.72} /></Centre>;
    case 'shapes': return <Centre><Window scene="shapes" width={1260} length={length} from={[300, 130, 1286]} to={[610, 330, 900]} /></Centre>;
    case 'board': return <Board length={length} />;
    case 'search': return <Centre><Window scene="search" width={1260} length={length} from={[0, 0, 1100]} to={[0, 130, 1300]} playTo={0.6} /></Centre>;
    case 'ask': return <Centre><Window scene="ai/ask" width={840} length={length} playTo={0.62} /></Centre>;
    case 'askopen': return <Centre><Window scene="ai/open" width={1300} length={length} playTo={0.5} from={[0, 0, 1586]} to={[330, 190, 1256]} move={[0.3, 0.7]} /></Centre>;
    case 'askpic': {
      const cut = Math.round(length * 0.42);
      return (
        <>
          <Sequence durationInFrames={cut}>
            <Centre><Window scene="ai/invoice" width={1300} length={cut} from={[0, 0, 1586]} to={[340, 190, 1000]} move={[0.1, 0.8]} /></Centre>
          </Sequence>
          <Sequence from={cut}>
            <Centre><Window scene="ai/picture" width={840} length={length - cut} playTo={0.7} /></Centre>
          </Sequence>
        </>
      );
    }
    case 'sticky': return (
      <>
        <AbsoluteFill style={{background: `linear-gradient(160deg, ${TEAL}, ${DEEP})`, top: 170}} />
        <Centre top={220}><div style={{transform: 'rotate(-1.5deg)'}}><Window scene="sticky" width={930} length={length} /></div></Centre>
      </>
    );
    case 'reminder': return <Centre top={200}><Window scene="reminder" width={950} length={length} /></Centre>;
    case 'dark': return <Dark length={length} />;
    case 'pinned': return <Pinned length={length} />;
    case 'onenote': return <Flow />;
    case 'private': return <Private />;
    default: return null;
  }
};

const Scene = ({scene, length}) => {
  const f = useCurrentFrame();
  const card = ['hunting', 'found', 'intro', 'end'].includes(scene.id); // these bring their own headline
  const night = scene.id === 'code';
  const fade = interpolate(f, [0, 9], [0, 1], {extrapolateRight: 'clamp'});
  return (
    <AbsoluteFill style={{opacity: scene.id === 'hunting' ? 1 : fade}}>
      <Backdrop dark={night} />
      <Body id={scene.id} length={length} />
      {!card && <Heading title={scene.title} sub={scene.sub} dark={night} />}
      {f < length && <Caption text={scene.caption || scene.say} seconds={scene.seconds} />}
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

const Tour = () => (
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

registerRoot(() => <Composition id="Tour" component={Tour} durationInFrames={TOTAL} fps={FPS} width={1920} height={1080} />);
