// capnl2: output-capacitor models scored on raw 1 ms records, settled readings first. Raw reading less model; nothing held or filtered.
// Windows by time after the step, against the end of the same dwell. SAME: end of dwell against other dwells at the same
// voltage in the same record (other history), by dwell length: pure capacitor history, the zero table cannot enter.
use std::{fs,env,thread,sync::{Arc,OnceLock,atomic::*}};
const NW:usize=20;
const TW:[(i64,i64);14]=[(5,15),(15,30),(30,60),(60,100),(100,200),(200,400),(400,800),(800,1500),(1500,3000),(3000,6000),(6000,12000),(12000,25000),(25000,50000),(50000,100000)];
const NM:[&str;NW]=["5-15","15-30","30-60","60-100","0.1-.2","0.2-.4","0.4-.8","0.8-1.5","1.5-3s","3-6s","6-12s","12-25s","25-50s","50-100","SAME<1","SAME1-3","SAME>3","SH5-30","SH30+","ENDtable"];
fn wt(j:usize)->f64{static E:OnceLock<Vec<f64>>=OnceLock::new();E.get_or_init(||match env::var("WTS"){Ok(s)=>s.split(',').map(|x|x.parse().unwrap()).collect(),_=>vec![0.3,0.5,0.8,1.0,1.3,2.0,3.0,5.0,7.0,9.0,10.0,10.0,10.0,8.0,3.0,6.0,10.0,0.3,0.6,0.0]})[j]}
pub struct Rec{name:String,v:Vec<f64>,raw:Vec<f64>,slow:Vec<f64>,fw:Vec<f64>,terms:Vec<Term>}
// one scored figure = sum of (mean over idx range list) * coefficient
struct Term{win:usize,parts:Vec<(f64,Arc<Vec<u32>>)>,t:usize,v:f64,dw:usize,abs:bool}
fn nums(l:&str)->Vec<f64>{l.split(',').map(|x|x.trim().parse().unwrap_or(f64::NAN)).collect()}
fn load(name:&str)->Rec{
  let old=["2","3","4","8"].contains(&name);let dir=if old{"D:/pio-build/capnl/log"}else{"D:/pio-build/raw"};
  let c=format!("D:/pio-build/capnl2/{name}.cache");
  let d:Vec<f64>=if let Ok(b)=fs::read(&c){b.chunks(8).map(|x|f64::from_le_bytes(x.try_into().unwrap())).collect()}else{
    let p=format!("{dir}/raw-{name}.bin");let a=fs::read_to_string(format!("{p}.ms.csv")).unwrap();let m=fs::read_to_string(format!("{p}.model.csv")).unwrap();
    let mut o=vec![];for(x,y)in a.lines().skip(1).zip(m.lines()){let x=nums(x);let y=nums(y);o.extend([x[1]/1000.0,x[2],x[4],x[5],x[6],x[7],y[1],y[2]]);}
    fs::write(&c,o.iter().flat_map(|x|x.to_le_bytes()).collect::<Vec<u8>>()).unwrap();o};
  let n=d.len()/8;let g=|i:usize,k:usize|d[i*8+k];
  let mut v:Vec<f64>=(0..n).map(|i|g(i,0)).collect();for i in 1..n{if !v[i].is_finite(){v[i]=v[i-1];}}
  let raw:Vec<f64>=(0..n).map(|i|if g(i,2).is_finite(){g(i,2)}else{0.0}).collect();
  let slow:Vec<f64>=(0..n).map(|i|g(i,7)).collect();let mut fw:Vec<f64>=(0..n).map(|i|g(i,6)).collect();if let Ok(q)=env::var("FWDIR"){for(i,l)in fs::read_to_string(format!("{q}/raw-{name}.bin.model.csv")).unwrap().lines().enumerate().take(n){fw[i]=nums(l)[1];}} /* the firmware's own code, replayed */
  let zero:Vec<f64>=(0..n).map(|i|if g(i,5).is_finite(){g(i,5)}else{0.0}).collect();
  let sat:Vec<bool>=(0..n).map(|i|g(i,1)!=0.0||!g(i,2).is_finite()||g(i,3)+zero[i]< -12600.0||raw[i]< -12300.0||g(i,4)>=380000.0).collect();
  let still:Vec<bool>=(0..n).map(|i|{let s=&v[i.saturating_sub(20)..(i+21).min(n)];s.iter().cloned().fold(f64::MIN,f64::max)-s.iter().cloned().fold(f64::MAX,f64::min)<0.004}).collect();
  let good:Vec<bool>=(0..n).map(|i|{let sl=if i>=3&&i+3<n{(v[i+3]+v[i+2]-v[i-3]-v[i-2]).abs()*100.0}else{9.0};!sat[i]&&v[i]>0.4&&(v[i]<3.1||v[i]>3.7)&&sl<0.4&&fw[i].abs()<200000.0}).collect();
  let mut terms=vec![];let mut ends:Vec<(f64,usize,usize,Arc<Vec<u32>>)>=vec![];let mut shorts=vec![];
  let(mut i,mut pe)=(0usize,0usize);
  while i<n{ if !still[i]{i+=1;continue;} let a=i;while i<n&&still[i]{i+=1;}let e=i-1;let len=e-a+1;
    let b=pe.max(a.saturating_sub(400));let mut t0=a;for q in b..=e.min(a+1500){if sat[q]{t0=q+1;}} pe=e;
    // dwell must end by a real move, else it is the same dwell cut by a wiggle; accept as it is
    let pick=|x:usize,y:usize|->Vec<u32>{(x..y.min(e+1)).filter(|&q|good[q]).map(|q|q as u32).collect()};
    if len>=400&&t0+300<e{let rl=(len/8).clamp(100,3000);let rf=pick(e+1-rl,e+1);if rf.len()<rl/2{continue;}let rf=Arc::new(rf);let dw=e+1-t0;
      for(j,&(x,y))in TW.iter().enumerate(){let(x,y)=(t0+x as usize,t0+y as usize);if y-t0>4*(y-x)&&false{} let ye=y.min(e+1-rl);if x>=ye||(ye-x)*2<y-x{continue;}let k=pick(x,ye);if k.len()*2<ye-x||k.len()<5{continue;}
        terms.push(Term{win:j,parts:vec![(1.0,Arc::new(k)),(-1.0,rf.clone())],t:t0,v:v[e],dw,abs:false});}
      ends.push((v[e],t0,dw,rf));}
    else if len>=40{for(j,x,y)in[(17usize,5usize,30usize),(18,30,400)]{let k=pick(t0+x,t0+y);if k.len()>=8{shorts.push((j,Arc::new(k),t0,v[e]));}}}}
  // same voltage, other history
  for q in 0..ends.len(){let m:Vec<usize>=(0..ends.len()).filter(|&r|(ends[r].0-ends[q].0).abs()<0.03).collect();if m.len()<2{continue;}
    let w=|r:usize|(ends[r].2 as f64/1000.0).min(20.0);let s:f64=m.iter().map(|&r|w(r)).sum();
    let parts=std::iter::once((1.0,ends[q].3.clone())).chain(m.iter().map(|&r|(-w(r)/s,ends[r].3.clone()))).collect();
    let dw=ends[q].2;terms.push(Term{win:if dw<1000{14}else if dw<3000{15}else{16},parts,t:ends[q].1,v:ends[q].0,dw,abs:false});}
  // short stops against the zero table, the record's own mean offset taken off
  let hz=zero.iter().any(|&z|z!=0.0);if hz&&!ends.is_empty(){let ne=ends.len() as f64;for e in &ends{shorts.push((19,e.3.clone(),e.1,e.0));}
    for(j,k,t,vv)in shorts{
    let parts=std::iter::once((1.0,k)).chain(ends.iter().map(|x|(-1.0/ne,x.3.clone()))).collect();terms.push(Term{win:j,parts,t,v:vv,dw:0,abs:true});}}
  let raw=if hz{raw.iter().zip(&zero).zip(&terms.iter().map(|_|0).chain(std::iter::repeat(0)).take(n).collect::<Vec<i32>>()).map(|((a,_),_)|*a).collect()}else{raw};
  let mut r=Rec{name:name.into(),v,raw,slow,fw,terms};r.v.push(0.0);r.v.pop();ZERO.get_or_init(||std::sync::Mutex::new(vec![])).lock().unwrap().push((name.to_string(),zero));r}
static ZERO:OnceLock<std::sync::Mutex<Vec<(String,Vec<f64>)>>>=OnceLock::new();
fn red(c:&[f64],t:&Term)->f64{t.parts.iter().map(|(w,k)|w*k.iter().map(|&i|c[i as usize]).sum::<f64>()/k.len() as f64).sum()}
fn redall(c:&[f64],r:&Rec)->Vec<f64>{ // cached means: ref vectors repeat a lot
  let mut h=std::collections::HashMap::new();
  r.terms.iter().map(|t|t.parts.iter().map(|(w,k)|w* *h.entry(Arc::as_ptr(k)).or_insert_with(||k.iter().map(|&i|c[i as usize]).sum::<f64>()/k.len() as f64)).sum()).collect()}
static EMP:OnceLock<f64>=OnceLock::new();
fn emp()->f64{*EMP.get_or_init(||env::var("EMP").ok().and_then(|x|x.parse().ok()).unwrap_or(1.0))}
// charge that goes in with t and comes out with t*q (q<1: out faster)
fn asy(x:&[f64],t:f64,q:f64)->Vec<f64>{let a=1.0-(-0.001/t).exp();let b=1.0-(-0.001/(t*q)).exp();let mut s=x[0];x.iter().map(|&u|{s+=(u-s)*if u>s{a}else{b};u-s}).collect()}
// trap at level c, width w, capture t, emission t*q: rate of its filling
fn trap(x:&[f64],c:f64,w:f64,t:f64,q:f64)->Vec<f64>{let o=|u:f64|1.0/(1.0+(-(u-c)/w).exp());let g=o(x[0])/t;let h=(1.0-o(x[0]))/(t*q);let mut n=g/(g+h);
  x.iter().map(|&u|{let a=o(u)/t;let b=(1.0-o(u))/(t*q);let k=a+b;let d=(a/k-n)*(1.0-(-0.001*k).exp());n+=d;d*1e6}).collect()}
fn lag(x:&[f64],tau:f64)->Vec<f64>{if emp()!=1.0{let a=1.0-(-0.001/tau).exp();let b=1.0-(-0.001*emp()/tau).exp();let mut s=x[0];return x.iter().map(|&u|{s+=(u-s)*if u.abs()<0.2{b}else{a};u-s}).collect();}
  let a=1.0-(-0.001/tau).exp();let mut s=x[0];x.iter().map(|&u|{s+=(u-s)*a;u-s}).collect()}
fn creep(v:&[f64],tau:f64,s:f64)->Vec<f64>{let ka=(-0.001/tau).exp();let kb=(-0.001*emp()/tau).exp();let mut x=v[0];v.iter().map(|&u|{let k=if u.abs()<0.2{kb}else{ka};let d=u-x;let z=(d.abs()/(2.0*s)).min(18.0);
  let n=if z<1e-3{d.abs()*k}else{2.0*s*(z.tanh()*k).atanh()};let n=if d<0.0{-n}else{n};let dx=d-n;x+=dx;dx*1000.0}).collect()}
fn still(v:&[f64],nf:f64)->Vec<f64>{let mut vf=v[0];let mut p=v[0];v.iter().map(|&u|{let mv=(u-p).abs()>0.003;p=u;if mv{vf=u;return 0.0;}let d=(u-vf)/8.192;vf+=d;d*nf*1000.0}).collect()}
fn chg(v:&[f64])->Vec<f64>{let mut vf=v[0];let mut p=v[0];let mut pc=v[0];let mut t=0i32;v.iter().map(|&u|{let d=u-p;p=u;if d.abs()>0.003{t=TAIL;}else if t>0{t-=1;}
  let vc=u-d*0.06;let c=(vc-pc)*46500.0*1000.0;pc=vc;let e=(u-vf)/8.192;vf+=e;if t>0{c}else{e*40000.0*1000.0}}).collect()}
const TAIL:i32=200;
fn creep32(v:&[f64],tau:f64,s:f64)->Vec<f64>{let b=-((-0.001/tau) as f32).exp_m1();let s=s as f32;let mut hi=v[0] as f32;let mut lo=0f32;v.iter().map(|&u|{let u=u as f32;let d=(u-hi)-lo;let e=(-d.abs()/s).max(-60.0).exp();
  let dx=(s*(b*(1.0-e*e)/(e*(2.0-b*(1.0-e)))).ln_1p()).min(d.abs());let dx=if d<0.0{-dx}else{dx};lo+=dx;let t=hi+lo;lo-=t-hi;hi=t;dx as f64*1000.0}).collect()}
fn play(v:&[f64],r:f64,t:f64)->Vec<f64>{let a=if t>0.0{1.0-(-0.001/t).exp()}else{0.0};let mut p=v[0];v.iter().map(|&u|{p=p.max(u-r).min(u+r);p+=(u-p)*a;p}).collect()}
// OUT+ before the record (pre-NAME.csv from pre.py, 0.1 s): every state starts from what the capacitor really went through
static PRE:OnceLock<std::sync::Mutex<std::collections::HashMap<String,Arc<Vec<f64>>>>>=OnceLock::new();
fn pre(n:&str)->Arc<Vec<f64>>{let m=PRE.get_or_init(Default::default);if let Some(x)=m.lock().unwrap().get(n){return x.clone();}
  let sec:usize=env::var("PRE").ok().and_then(|x|x.parse().ok()).unwrap_or(1800);
  let v:Vec<f64>=if sec==0{vec![]}else{fs::read_to_string(format!("D:/pio-build/capnl2/pre-{n}.csv")).map(|s|s.lines().map(|l|l.trim().parse().unwrap()).collect()).unwrap_or(vec![])};
  let v=&v[v.len().saturating_sub(sec*10)..];let o:Vec<f64>=v.iter().enumerate().flat_map(|(i,&a)|{let b=*v.get(i+1).unwrap_or(&a);(0..100).map(move|k|a+(b-a)*k as f64/100.0)}).collect();
  let o=Arc::new(o);m.lock().unwrap().insert(n.into(),o.clone());o}
// highest recent OUT+, fading towards OUT+ with tm s; f<1: only that share of a rise into new ground
fn ratch(v:&[f64],tm:f64)->Vec<f64>{let a=1.0-(-0.001/tm).exp();let mut m=v[0];v.iter().map(|&u|{if u>m{m=u}else{m+=(u-m)*a}m}).collect()}
fn feats(r0:&Rec,spec:&str,f0:&mut dyn FnMut(Vec<f64>)){
  let p=pre(&r0.name);let np=p.len();struct Q{v:Vec<f64>,fw:Vec<f64>}let mut e=Vec::with_capacity(np+r0.v.len());e.extend_from_slice(&p);e.extend_from_slice(&r0.v);let r=Q{v:e,fw:r0.fw.clone()};
  let f=&mut|c:Vec<f64>|{if c.len()==r0.v.len(){f0(c)}else{f0(c[np..].to_vec())}};
  for part in spec.split('+'){let a:Vec<&str>=part.split(':').collect();let l=|i:usize|->Vec<f64>{a[i].split(',').map(|x|x.parse().unwrap()).collect()};
    match a[0]{"S"|"C"|"T"|"F"=>{},"fw"=>f(r.fw.clone()),
      "lin"=>for t in l(1){f(lag(&r.v,t/1000.0))},
      "dv"=>f((0..r.v.len()).map(|i|if i>0{(r.v[i]-r.v[i-1])*1000.0}else{0.0}).collect()),
      "sq"=>{let q:Vec<f64>=r.v.iter().map(|x|x*x/10.0).collect();for t in l(1){f(lag(&q,t/1000.0))}},
      "low"=>{let k=l(2)[0];let q:Vec<f64>=r.v.iter().map(|x|k*(1.0-(-x.max(0.0)/k).exp())).collect();for t in l(1){f(lag(&q,t/1000.0))}},
      "creep"=>for s in l(2){for t in l(1){f(creep(&r.v,t/1000.0,s))}},
      "creep32"=>for s in l(2){for t in l(1){f(creep32(&r.v,t/1000.0,s))}},
      "creepq"=>{let b=l(3)[0];let q:Vec<f64>=r.v.iter().map(|x|x+b*x*x).collect();for s in l(2){for t in l(1){f(creep(&q,t/1000.0,s))}}},
      "creepc"=>for s in l(2){for t in l(1){let c=creep(&r.v,t/1000.0,s);f(c.iter().zip(&r.v).map(|(a,b)|a*(b-7.0)/7.0).collect())}},
      "rat"=>for m in l(2){let p=ratch(&r.v,m);for t in l(1){f(lag(&p,t/1000.0))}},                       // lag of the recent maximum
      "ratq"=>for m in l(2){let p:Vec<f64>=ratch(&r.v,m).iter().map(|x|x*x/10.0).collect();for t in l(1){f(lag(&p,t/1000.0))}},
      "gap"=>for m in l(2){let p=ratch(&r.v,m);let g:Vec<f64>=p.iter().zip(&r.v).map(|(a,b)|a-b).collect();for t in l(1){let c=lag(&r.v,t/1000.0);f(c.iter().zip(&g).map(|(a,b)|a*b/5.0).collect())}}, // lag scaled by how far below the maximum
      "asy"=>for q in l(2){for t in l(1){f(asy(&r.v,t/1000.0,q))}},
      "trap"=>for q in l(4){for c in l(2){for t in l(1){f(trap(&r.v,c,l(3)[0],t/1000.0,q))}}},
      "play"=>for q in l(2){let p=play(&r.v,q,l(3)[0]);for t in l(1){f(lag(&p,t/1000.0))}},
      _=>panic!("{part}")}}}
struct Row{rec:usize,ti:usize,win:usize,y:f64,x:Vec<f64>}
static OLDW:OnceLock<Vec<f64>>=OnceLock::new();
fn solve(mut a:Vec<Vec<f64>>,mut b:Vec<f64>)->Vec<f64>{let n=b.len();for i in 0..n{let p=(i..n).max_by(|&x,&y|a[x][i].abs().total_cmp(&a[y][i].abs())).unwrap();a.swap(i,p);b.swap(i,p);
  for k in i+1..n{let f=a[k][i]/a[i][i];for j in i..n{let t=a[i][j];a[k][j]-=f*t;}b[k]-=f*b[i];}}
  for i in(0..n).rev(){for j in i+1..n{b[i]-=a[i][j]*b[j];}b[i]/=a[i][i];}b}
fn dot(a:&[f64],b:&[f64])->f64{a.iter().zip(b).map(|(a,b)|a*b).sum()}
fn fit(rows:&[&Row],lam:f64)->Vec<f64>{let n=rows[0].x.len();let mut w=vec![0.0;n];
  for it in 0..8{let mut g=vec![vec![0.0;n];n];let mut b=vec![0.0;n];
    for r in rows{let s=wt(r.win);let mut q=s*s*OLDW.get().map_or(1.0,|v|v[r.rec]);if it>0{let e=(r.y-dot(&r.x,&w)).abs()*s;if e>1000.0{q*=1000.0/e;}}
      for i in 0..n{let z=q*r.x[i];b[i]+=z*r.y;for j in 0..=i{g[i][j]+=z*r.x[j];}}}
    for i in 0..n{for j in 0..i{g[j][i]=g[i][j];}}for i in 0..n{g[i][i]*=1.0+lam;g[i][i]+=1e-9;}w=solve(g,b);}w}
fn table(e:&[(usize,usize,f64)])->String{let mut s=String::new();let mut t=0.0;for j in 0..NW{let x:Vec<f64>=e.iter().filter(|q|q.1==j).map(|q|q.2).collect();if x.is_empty(){s+="         -";continue;}
  let r=(x.iter().map(|a|a*a).sum::<f64>()/x.len() as f64).sqrt();t+=wt(j)*r;s+=&format!("{:>10}",format!("{:.0}/{:.0}",r,x.iter().fold(0.0f64,|a,b|a.max(b.abs()))));}s+&format!("  T{t:.0}")}
fn main(){let av:Vec<String>=env::args().skip(1).collect();let verb=env::var("VERB").is_ok();let lam:f64=env::var("LAM").ok().and_then(|x|x.parse().ok()).unwrap_or(1e-3);let cv=env::var("CV").unwrap_or("rec".into());
  let names=env::var("NAMES").unwrap_or("2,3,4,8,9,10,11,12,casesA,casesB,casesR,spike1,V1,X1,Y1,Z1".into());
  let hs:Vec<_>=names.split(',').map(|n|{let n=n.to_string();thread::spawn(move||load(&n))}).collect();let recs:Arc<Vec<Rec>>=Arc::new(hs.into_iter().map(|h|h.join().unwrap()).collect());
  if let Some(w)=env::var("OLD").ok().and_then(|x|x.parse::<f64>().ok()){let _=OLDW.set(names.split(',').map(|n|if ["N1","O2","O3","P1","Q1","R1","T1"].contains(&n){1.0}else{w}).collect());}
  let zs=ZERO.get().unwrap().lock().unwrap();let zero:Arc<Vec<Vec<f64>>>=Arc::new(recs.iter().map(|r|zs.iter().find(|z|z.0==r.name).unwrap().1.clone()).collect());drop(zs);
  println!("rms/worst nA  {}",NM.iter().map(|x|format!("{x:>10}")).collect::<String>().split_off(4));
  println!("figures     {}",(0..NW).map(|j|format!("{:>10}",recs.iter().map(|r|r.terms.iter().filter(|t|t.win==j).count()).sum::<usize>())).collect::<String>());
  let ys=|base:&dyn Fn(&Rec)->Vec<f64>|->Vec<Vec<f64>>{recs.iter().enumerate().map(|(ri,r)|{let b=base(r);let y:Vec<f64>=r.raw.iter().zip(&b).map(|(a,b)|a-b).collect();let y2:Vec<f64>=y.iter().zip(&zero[ri]).map(|(a,b)|a-b).collect();
    let q=redall(&y,r);let q2=redall(&y2,r);r.terms.iter().enumerate().map(|(i,t)|if t.abs{q2[i]}else{q[i]}).collect()}).collect()};
  let grp=|ri:usize,t:usize|->usize{match cv.as_str(){"rec"=>ri,"new"=>(ri>=12) as usize^1,_=>(t/20000+ri)%5}};
  let show=|n:&str,e:&[(usize,usize,f64)],late:&[(usize,usize,f64)]|{println!("{n}\n  all       {}\n  after 20 s{}",table(e),table(late));if verb{for(i,r)in recs.iter().enumerate(){let q:Vec<_>=e.iter().filter(|x|x.0==i).cloned().collect();println!("  {:<10}{}",r.name,table(&q));}}};
  let yb=ys(&|r|r.fw.clone());let mut e=vec![];let mut el=vec![];for(ri,r)in recs.iter().enumerate(){for(i,t)in r.terms.iter().enumerate(){if cv!="new"||ri>=12{e.push((ri,t.win,yb[ri][i]));if t.t>=20000{el.push((ri,t.win,yb[ri][i]));}}}}show("BOARD now",&e,&el);
  // noise floor of each figure: spread of 20 ms block means inside each averaged stretch, detrended by differences
  {let mut z=vec![];for(ri,r)in recs.iter().enumerate(){if cv=="new"&&ri<12{continue;}for t in &r.terms{let mut q=0.0;for(w,k)in &t.parts{let b:Vec<f64>=k.chunks_exact(20).map(|c|c.iter().map(|&i|r.raw[i as usize]).sum::<f64>()/20.0).collect();
    if b.len()>=4{let d=b.windows(2).map(|x|(x[1]-x[0]).powi(2)).sum::<f64>()/(2.0*(b.len()-1) as f64);q+=w*w*d/b.len() as f64;}}z.push((ri,t.win,q.sqrt()));}}show("NOISE FLOOR of the figures (windows under 80 ms not counted)",&z,&z);}
  let yf=Arc::new(ys(&|r|r.fw.clone()));let y0=Arc::new(ys(&|r|vec![0.0;r.v.len()]));let y1=Arc::new(ys(&|r|r.slow.clone()));let y3=Arc::new(ys(&|r|chg(&r.v)));let y2=Arc::new(ys(&|r|still(&r.v,40000.0)));
  for spec in av.iter(){ // features in parallel over records
    let rows:Vec<Row>=thread::scope(|sc|{let h:Vec<_>=recs.iter().enumerate().map(|(ri,r)|{let y=if spec.starts_with("F+"){&yf}else if spec.starts_with("S+"){&y1}else if spec.starts_with("C+"){&y2}else if spec.starts_with("T+"){&y3}else{&y0};sc.spawn(move||{let mut x=vec![vec![];r.terms.len()];
        feats(r,spec,&mut|c|{for(i,z)in redall(&c,r).into_iter().enumerate(){x[i].push(z);}});
        x.into_iter().enumerate().map(|(i,x)|Row{rec:ri,ti:i,win:r.terms[i].win,y:y[ri][i],x}).collect::<Vec<_>>()})}).collect();h.into_iter().flat_map(|h|h.join().unwrap()).collect()});
    let nf=match cv.as_str(){"rec"=>recs.len(),"new"=>1,_=>5};let g=|r:&Row|grp(r.rec,recs[r.rec].terms[r.ti].t);
    let es:Vec<Vec<(usize,usize,f64,usize)>>=thread::scope(|sc|{let h:Vec<_>=(0..nf).map(|t|{let rows=&rows;let g=&g;sc.spawn(move||{let tr:Vec<&Row>=rows.iter().filter(|r|g(r)!=t).collect();let w=fit(&tr,lam);
      rows.iter().filter(|r|g(r)==t).map(|r|(r.rec,r.win,r.y-dot(&r.x,&w),r.ti)).collect::<Vec<_>>()})}).collect();h.into_iter().map(|h|h.join().unwrap()).collect()});
    let ev:Vec<_>=es.into_iter().flatten().collect();show(&format!("{spec}  [{} terms]",rows[0].x.len()),&ev.iter().map(|x|(x.0,x.1,x.2)).collect::<Vec<_>>(),&ev.iter().filter(|x|recs[x.0].terms[x.3].t>=20000).map(|x|(x.0,x.1,x.2)).collect::<Vec<_>>());
    if verb{let mut b:Vec<_>=ev.iter().filter(|x|x.1>=7&&x.1<17).collect();b.sort_by(|a,b|(b.2.abs()).total_cmp(&a.2.abs()));for x in b.iter().take(25){let t=&recs[x.0].terms[x.3];println!("     {:<7} t {:.1} s {:.2} V {} dwell {} ms: new {:.0} board {:.0}",recs[x.0].name,t.t as f64/1000.0,t.v,NM[x.1],t.dw,x.2,yb[x.0][x.3]);}
      let w=fit(&rows.iter().collect::<Vec<_>>(),lam);if !spec.starts_with("S"){let mut acc=[[0.0f64;2];3];let mut c=[0.0f64;2];for r in recs.iter(){let mut m=if spec.starts_with("F+"){r.fw.clone()}else if spec.starts_with("T+"){chg(&r.v)}else if spec.starts_with("C+"){still(&r.v,40000.0)}else{vec![0.0;r.v.len()]};let mut i=0;feats(r,spec,&mut|x|{for(a,b)in m.iter_mut().zip(&x){*a+=w[i]*b;}i+=1;});
        for t in &r.terms{if t.win!=16{continue;}let k=&t.parts[0].1;for(q,n)in[(0usize,1usize),(1,20)]{let z=|c:&dyn Fn(usize)->f64|->Vec<f64>{k.chunks_exact(n).map(|x|x.iter().map(|&i|c(i as usize)).sum::<f64>()/n as f64).collect()};
          for(p,y)in[z(&|i|r.raw[i]),z(&|i|r.raw[i]-r.fw[i]),z(&|i|r.raw[i]-m[i])].iter().enumerate(){let d:f64=y.windows(2).map(|x|(x[1]-x[0]).powi(2)/2.0).sum();acc[p][q]+=d;if p==0{c[q]+=(y.len()-1) as f64;}}}}}
        println!("     noise at rest 1 ms / 20 ms: raw {:.0}/{:.0}, board {:.0}/{:.0}, new {:.0}/{:.0}",(acc[0][0]/c[0]).sqrt(),(acc[0][1]/c[1]).sqrt(),(acc[1][0]/c[0]).sqrt(),(acc[1][1]/c[1]).sqrt(),(acc[2][0]/c[0]).sqrt(),(acc[2][1]/c[1]).sqrt());}
      println!("     weights {}",w.iter().map(|x|format!("{x:.1}")).collect::<Vec<_>>().join(","));}
  }}
