// The opening of the tour, for students: hunting for handwritten notes, then finding them in Noted.
// An original drawn character; everything here is shapes, nothing is a picture of a person.
import React from 'react';
import {AbsoluteFill, Img, interpolate, spring, staticFile, useCurrentFrame, useVideoConfig, Easing} from 'remotion';

const TEAL = '#1f8f80', DEEP = '#0c4a43', INK = '#14222b', CREAM = '#fff9e3', NOTE = '#ffe77a';
const SKIN = '#f2bc94', SHADE = '#dd9f77', HAIR = '#3a2418', HOOD = '#e4655a', HOOD2 = '#c84f46';
const FONT = '"Segoe UI Variable Display", "Segoe UI", sans-serif';
const clamp = {extrapolateLeft: 'clamp', extrapolateRight: 'clamp'};

const usePop = (delay, damping = 12) => {
  const frame = useCurrentFrame();
  const {fps} = useVideoConfig();
  return spring({frame: frame - delay, fps, config: {damping, mass: 0.7}});
};

// A sheet of handwritten paper: ruled, with wavy scribbles.
const Sheet = ({x, y, angle = 0, w = 120, h = 156, opacity = 1}) => (
  <g transform={`translate(${x} ${y}) rotate(${angle})`} opacity={opacity}>
    <rect x={-w / 2} y={-h / 2} width={w} height={h} rx="5" fill="#fffef8" stroke="#c9c3ad" strokeWidth="2" />
    <line x1={-w / 2 + 18} y1={-h / 2} x2={-w / 2 + 18} y2={h / 2} stroke="#f0a5a0" strokeWidth="2" />
    {[0, 1, 2, 3, 4, 5].map((i) => (
      <path key={i} d={`M ${-w / 2 + 26} ${-h / 2 + 28 + i * 21} q 8 -8 16 0 t 16 0 t 16 0 ${i % 2 ? '' : 't 16 0'}`}
        fill="none" stroke="#45607a" strokeWidth="2.4" strokeLinecap="round" />
    ))}
  </g>
);

const Book = ({x, y, w, colour}) => (
  <g>
    <rect x={x} y={y} width={w} height="34" rx="6" fill={colour} />
    <rect x={x + 14} y={y + 8} width={w - 40} height="5" rx="2" fill="rgba(255,255,255,.55)" />
    <rect x={x + w - 16} y={y + 4} width="10" height="26" rx="2" fill="#fff7e0" />
  </g>
);

// mood: 'worried' or 'happy'
const Student = ({mood, left, right, tilt, look}) => {
  const f = useCurrentFrame();
  const blink = f % 78 < 4 ? 0.15 : 1;
  const happy = mood === 'happy';
  // an arm: shoulder, elbow, hand; the sleeve is a thick rounded line
  const arm = (sx, sy, ex, ey, hx, hy) => (
    <g>
      <path d={`M ${sx} ${sy} Q ${ex} ${ey} ${hx} ${hy}`} fill="none" stroke={HOOD2} strokeWidth="62" strokeLinecap="round" />
      <circle cx={hx} cy={hy} r="30" fill={SKIN} />
    </g>
  );
  return (
    <g>
      <path d="M 805 800 C 810 640 870 590 960 590 C 1050 590 1110 640 1115 800 Z" fill={HOOD} />
      <path d="M 905 598 Q 960 668 1015 598" fill="none" stroke={HOOD2} strokeWidth="20" strokeLinecap="round" />
      <line x1="938" y1="642" x2="934" y2="708" stroke={CREAM} strokeWidth="5" strokeLinecap="round" />
      <line x1="982" y1="642" x2="988" y2="700" stroke={CREAM} strokeWidth="5" strokeLinecap="round" />
      <g transform={`rotate(${tilt} 960 580)`}>
        <rect x="932" y="545" width="56" height="66" rx="24" fill={SHADE} />
        <circle cx="960" cy="470" r="112" fill={SKIN} />
        <circle cx="848" cy="482" r="22" fill={SKIN} /><circle cx="1072" cy="482" r="22" fill={SKIN} />
        <path d="M 845 470 C 828 340 945 312 1000 340 C 1075 345 1100 400 1076 472 C 1060 430 1048 412 1030 398 C 985 432 905 432 872 410 C 860 428 852 448 845 470 Z" fill={HAIR} />
        <circle cx="1012" cy="338" r="38" fill={HAIR} />
        {/* glasses and eyes */}
        {[915, 1005].map((cx) => (
          <g key={cx}>
            <circle cx={cx} cy="478" r="33" fill="rgba(255,255,255,.35)" stroke={INK} strokeWidth="7" />
            <ellipse cx={cx + look} cy="480" rx="8" ry={10 * blink} fill={INK} />
          </g>
        ))}
        <path d="M 948 476 Q 960 468 972 476" fill="none" stroke={INK} strokeWidth="7" />
        <path d={happy ? 'M 886 432 Q 912 418 940 430' : 'M 886 440 L 940 420'} fill="none" stroke={HAIR} strokeWidth="9" strokeLinecap="round" />
        <path d={happy ? 'M 980 430 Q 1008 418 1034 432' : 'M 980 420 L 1034 440'} fill="none" stroke={HAIR} strokeWidth="9" strokeLinecap="round" />
        {happy
          ? <path d="M 922 528 Q 960 576 998 528 Z" fill="#8c2f33" stroke="#8c2f33" strokeWidth="6" strokeLinejoin="round" />
          : <path d="M 930 552 Q 945 534 960 546 T 992 544" fill="none" stroke="#8c2f33" strokeWidth="8" strokeLinecap="round" />}
        <circle cx="884" cy="526" r="16" fill="#ee9c86" opacity=".6" /><circle cx="1036" cy="526" r="16" fill="#ee9c86" opacity=".6" />
        {!happy && <path d={`M 1068 ${398 + (f % 40)} q -16 26 0 36 q 16 -10 0 -36`} fill="#8fd0f0" />}
      </g>
      {arm(850, 660, ...left)}
      {arm(1070, 660, ...right)}
    </g>
  );
};

const Room = ({night, children}) => (
  <AbsoluteFill style={{fontFamily: FONT,
    background: night ? 'linear-gradient(180deg,#1b2a44,#33406a)' : `linear-gradient(160deg,${CREAM},#d8f0ea)`}}>
    {children}
  </AbsoluteFill>
);

const Desk = () => (
  <g>
    <rect x="300" y="790" width="1320" height="38" rx="12" fill="#a8704a" />
    <rect x="340" y="828" width="1240" height="24" fill="#8c5a3a" />
    <rect x="360" y="852" width="34" height="230" fill="#7b4d32" /><rect x="1526" y="852" width="34" height="230" fill="#7b4d32" />
  </g>
);

// The search: rummaging, papers flying, the clock running.
export const Hunting = ({length}) => {
  const f = useCurrentFrame();
  const one = usePop(0), two = usePop(Math.round(length * 0.68)), bubble = usePop(70), late = usePop(Math.round(length * 0.62));
  const wave = Math.sin(f / 3.2), wave2 = Math.sin(f / 3.9 + 2);
  // sheets thrown up behind the student, one after another
  const thrown = [0, 1, 2, 3, 4, 5, 6, 7].map((i) => {
    const t = ((f + i * 13) % 104) / 104;
    const side = i % 2 ? 1 : -1;
    return {x: 960 + side * (150 + t * (330 + (i % 3) * 70)), y: 770 - Math.sin(t * Math.PI) * (300 + (i % 4) * 55) + t * 150,
      angle: side * t * 260 + i * 25, opacity: interpolate(t, [0, 0.08, 0.86, 1], [0, 1, 1, 0])};
  });
  const zoom = interpolate(f, [0, length], [1, 1.06], {...clamp, easing: Easing.inOut(Easing.quad)});
  return (
    <Room night>
      <svg width="1920" height="1080" viewBox="0 0 1920 1080" style={{transform: `scale(${zoom})`, transformOrigin: '960px 640px'}}>
        <circle cx="430" cy="640" r="330" fill="#ffd978" opacity=".10" />
        {/* a window with the moon, and a clock that will not wait */}
        <rect x="170" y="300" width="250" height="230" rx="14" fill="#0f1a30" stroke="#5c6a96" strokeWidth="12" />
        <circle cx="340" cy="372" r="36" fill="#fff3bf" /><circle cx="356" cy="362" r="32" fill="#0f1a30" />
        <circle cx="1620" cy="400" r="86" fill="#fffdf4" stroke="#5c6a96" strokeWidth="14" />
        <line x1="1620" y1="400" x2="1620" y2="336" stroke={INK} strokeWidth="8" strokeLinecap="round" transform={`rotate(${f * 7} 1620 400)`} />
        <line x1="1620" y1="400" x2="1664" y2="400" stroke={HOOD2} strokeWidth="10" strokeLinecap="round" transform={`rotate(${f * 0.6 - 60} 1620 400)`} />
        {thrown.map((s, i) => <Sheet key={i} {...s} />)}
        <Student mood="worried" tilt={wave * 5} look={Math.round(wave2 * 9)}
          left={[715, 700 + wave * 40, 790 - wave2 * 50, 742 + wave * 55]}
          right={[1215, 690 - wave * 40, 1140 + wave * 60, 728 - wave2 * 70]} />
        <Sheet x={1150 + wave * 60} y={690 - wave2 * 70} angle={wave * 16} />
        <Desk />
        <Sheet x={700} y={776} angle={82} /><Sheet x={830} y={780} angle={96} /><Sheet x={1290} y={778} angle={-86} />
        <Book x={360} y={756} w={230} colour="#3f7fb5" /><Book x={378} y={722} w={196} colour="#e0a33b" /><Book x={368} y={688} w={214} colour="#5b9d68" />
        {/* lamp and mug */}
        <path d="M 470 688 L 470 610 L 540 560" fill="none" stroke="#cfd6e6" strokeWidth="12" strokeLinecap="round" />
        <path d="M 520 536 L 596 560 L 560 610 Z" fill={NOTE} />
        <rect x="1440" y="720" width="76" height="70" rx="12" fill="#f4f1e8" />
        <path d="M 1514 736 q 36 4 0 40" fill="none" stroke="#f4f1e8" strokeWidth="11" />
        {[0, 1].map((i) => <path key={i} d={`M ${1462 + i * 28} 708 q ${12 * Math.sin(f / 8 + i)} -22 0 -44`} fill="none" stroke="#dfe6f5" strokeWidth="6" strokeLinecap="round" opacity=".6" />)}
        <g transform={`translate(1285 535) scale(${bubble})`}>
          <circle cx="-150" cy="74" r="13" fill="#fff" /><circle cx="-112" cy="52" r="21" fill="#fff" />
          <rect x="-95" y="-62" width="390" height="118" rx="56" fill="#fff" />
          <text x="100" y="10" textAnchor="middle" fontSize="38" fontWeight="700" fill={INK}>Where is it?!</text>
        </g>
      </svg>
      <div style={{position: 'absolute', top: 40, width: '100%', textAlign: 'center'}}>
        <div style={{fontSize: 66, fontWeight: 800, color: '#fff', letterSpacing: -1.5, transform: `scale(${0.8 + one * 0.2})`, opacity: one}}>Lost in your lecture notes, drowning in research papers</div>
        <div style={{fontSize: 50, marginTop: 14, fontWeight: 700, color: NOTE, transform: `translateY(${(1 - two) * 40}px)`, opacity: two}}>Noted is your solution.</div>
      </div>
      <div style={{position: 'absolute', left: 175, top: 575, transform: `scale(${late}) rotate(6deg)`, background: HOOD, color: '#fff',
        fontSize: 40, fontWeight: 800, padding: '12px 26px', borderRadius: 14}}>Exam: 9 a.m.</div>
    </Room>
  );
};

// The other way: the notes are in Noted, and one search finds the page.
export const Found = ({length}) => {
  const f = useCurrentFrame();
  const panel = usePop(6, 16), word = 'photosynthesis';
  const typed = word.slice(0, Math.max(0, Math.floor((f - 24) / 2.4)));
  const hit = usePop(24 + Math.ceil(word.length * 2.4) + 4);
  const head = usePop(2);
  const cheer = Math.sin(f / 7) * 10;
  return (
    <Room>
      <svg width="1920" height="1080" viewBox="0 0 1920 1080">
        <g transform="translate(-520 0)">
          <Student mood="happy" tilt={Math.sin(f / 16) * 3} look={8}
            left={[760, 760, 845, 776]} right={[1215, 650, 1170, 500 + cheer]} />
          <Desk />
          {/* the back of an open laptop */}
          <path d="M 850 790 L 872 668 Q 876 652 892 652 L 1028 652 Q 1044 652 1048 668 L 1070 790 Z" fill="#c3ccd4" />
          <circle cx="960" cy="720" r="16" fill={TEAL} />
        </g>
      </svg>
      <div style={{position: 'absolute', top: 54, width: '100%', textAlign: 'center', opacity: head,
        transform: `translateY(${(1 - head) * 40}px)`}}>
        <div style={{fontSize: 92, fontWeight: 800, color: INK, letterSpacing: -2}}>Keep them in Noted.</div>
        <div style={{fontSize: 40, fontWeight: 600, color: TEAL}}>Lectures, reading and research in one place</div>
      </div>
      <div style={{position: 'absolute', left: 900, top: 300, width: 860, transform: `translateX(${(1 - panel) * 1100}px)`,
        background: '#fff', borderRadius: 24, boxShadow: '0 30px 70px rgba(8,45,50,.25)', padding: 34, boxSizing: 'border-box'}}>
        <div style={{display: 'flex', alignItems: 'center', gap: 20}}>
          <Img src={staticFile('logo.png')} style={{width: 76}} />
          <div style={{flex: 1, border: `4px solid ${TEAL}`, borderRadius: 14, padding: '0 22px', fontSize: 40, lineHeight: '76px', height: 76, color: INK, whiteSpace: 'nowrap'}}>
            {typed}<span style={{opacity: f % 20 < 10 ? 1 : 0, color: TEAL}}>|</span>
          </div>
        </div>
        <div style={{marginTop: 28, background: NOTE, borderRadius: 18, padding: '28px 34px', opacity: hit,
          transform: `scale(${0.85 + hit * 0.15})`, color: INK}}>
          <div style={{fontSize: 40, fontWeight: 800}}>Biology, lecture 7</div>
          <div style={{fontSize: 30, marginTop: 10}}><span style={{background: '#9fe0d3', padding: '0 6px'}}>Photosynthesis</span>: light reactions first, then the Calvin cycle.</div>
          <div style={{fontSize: 24, marginTop: 16, color: '#6a6134'}}>Found in your notes in a moment</div>
        </div>
      </div>
    </Room>
  );
};
