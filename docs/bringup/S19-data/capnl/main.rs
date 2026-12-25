// capnl: compare output-capacitor models on raw 1 ms records, leave-one-record-out.
// Reading less the model, each stop's own last 100 ms taken off (as ret3.py). Nothing is held or filtered.
use std::{fs, env, thread, sync::Arc};
const WIN:[(i64,i64);8]=[(2,5),(5,15),(15,30),(30,60),(60,100),(100,200),(200,400),(400,800)];
const WT:[f64;12]=[0.25,0.35,0.6,1.0,1.2,1.5,1.5,1.0,0.8,0.4,0.7,0.9];
fn wt(j:usize)->f64{static E:std::sync::OnceLock<(f64,f64)>=std::sync::OnceLock::new();let e=E.get_or_init(||{let g=|n:&str|std::env::var(n).ok().and_then(|x|x.parse().ok()).unwrap_or(1.0);(g("WEND"),g("WLATE"))});
  WT[j]*match j{8=>e.0,6|7=>e.1,_=>1.0}}
struct Rec{zero:Vec<f64>,name:String,v:Vec<f64>,raw:Vec<f64>,slow:Vec<f64>,fw:Vec<f64>,hys:Vec<f64>,sat:Vec<f64>,stops:Vec<Stop>}
struct Stop{abs:bool,bins:Vec<(usize,Vec<usize>)>,rf:Vec<usize>,dv:f64,v:f64}
fn nums(l:&str)->Vec<f64>{l.split(',').map(|x|x.trim().parse().unwrap_or(f64::NAN)).collect()}
fn load(name:&str)->Rec{
  let p=format!("D:/pio-build/raw/raw-{}.bin",name);
  let d:Vec<Vec<f64>>=fs::read_to_string(format!("{p}.ms.csv")).unwrap().lines().skip(1).map(nums).collect();
  let m:Vec<Vec<f64>>=fs::read_to_string(format!("{p}.model.csv")).unwrap().lines().map(nums).collect();
  let h:Vec<Vec<f64>>=fs::read_to_string(format!("{p}.mhys.csv")).unwrap().lines().map(nums).collect();
  let n=d.len().min(m.len()).min(h.len());
  let mut v:Vec<f64>=(0..n).map(|i|d[i][1]/1000.0).collect();
  for i in 1..n{if !v[i].is_finite(){v[i]=v[i-1];}}
  let still:Vec<bool>=(0..n).map(|i|{let(a,b)=(i.saturating_sub(20),(i+21).min(n));let s=&v[a..b];
    s.iter().cloned().fold(f64::MIN,f64::max)-s.iter().cloned().fold(f64::MAX,f64::min)<0.004}).collect();
  let mut since=vec![0i64;n];let mut c=0;for i in 0..n{c=if still[i]{c+1}else{0};since[i]=c;}
  let raw:Vec<f64>=(0..n).map(|i|if d[i][4].is_finite(){d[i][4]}else{0.0}).collect();
  let slow:Vec<f64>=(0..n).map(|i|m[i][2]).collect();
  let sat:Vec<bool>=(0..n).map(|i|d[i][2]!=0.0||!(d[i][5]> -11500.0)||!(d[i][6]<380000.0)||!d[i][4].is_finite()).collect();
  let good:Vec<bool>=(0..n).map(|i|{let sl=if i>=3&&i+3<n{(v[i+3]+v[i+2]-v[i-3]-v[i-2]).abs()/10.0*1000.0}else{9.0};
    !sat[i]&&v[i]>1.2&&(v[i]<3.1||v[i]>3.7)&&sl<0.4&&slow[i].abs()<30000.0}).collect();
  let mut stops=vec![];let mut pe=0usize;
  for e in 0..n{ if !(since[e]>0&&(e+1==n||since[e+1]==0)){continue;}
    let len=since[e] as usize;let a=e+1-len;
    if len>=400{
      let rf:Vec<usize>=(e-99..=e).filter(|&i|good[i]).collect();
      let b=pe.max(a.saturating_sub(400));let mut t0=a;
      for i in b..(a+300).min(n){if sat[i]{t0=i+1;}}
      if rf.len()>=50{ let mut bins=vec![];
        for(j,&(w0,w1))in WIN.iter().enumerate(){let k:Vec<usize>=(t0+w0 as usize..(t0+w1 as usize).min(e-99)).filter(|&i|good[i]).collect();if k.len()>=3{bins.push((j,k));}}
        stops.push(Stop{abs:false,bins,rf:rf.clone(),dv:v[e]-v[pe],v:v[e]});}
      if rf.len()>=50{let k=rf.clone();stops.push(Stop{abs:true,bins:vec![(8,k)],rf,dv:v[e]-v[pe],v:v[e]});}
    } else if len>=40 { let b=pe.max(a.saturating_sub(400));let mut t0=a;for i in b..=e{if sat[i]{t0=i+1;}}
      let mut bins=vec![];for(j,w0,w1)in[(9usize,5usize,30usize),(10,30,100),(11,100,400)]{let k:Vec<usize>=(t0+w0..(t0+w1).min(e)).filter(|&i|good[i]).collect();if k.len()>=8{bins.push((j,k));}}
      if !bins.is_empty(){let rf=bins[0].1.clone();stops.push(Stop{abs:true,bins,rf,dv:v[e]-v[pe],v:v[e]});}
    } pe=e;}
  Rec{name:name.into(),zero:(0..n).map(|i|if d[i][7].is_finite(){d[i][7]}else{0.0}).collect(),sat:(0..n).map(|i|if !sat[i]{0.0}else if d[i][2]!=0.0||d[i][4]>0.0&&d[i][6]>=380000.0{1.0}else{-1.0}).collect(),fw:(0..n).map(|i|m[i][1]).collect(),hys:(0..n).map(|i|h[i][1]).collect(),v,raw,slow,stops}
}
fn avg(x:&[f64],k:&[usize])->f64{k.iter().map(|&i|x[i]).sum::<f64>()/k.len() as f64}
// features. each returns columns over the record
fn lag(x:&[f64],tau:f64)->Vec<f64>{let a=1.0-(-0.001/tau).exp();let mut s=x[0];x.iter().map(|&u|{s+=(u-s)*a;u-s}).collect()}
fn play(v:&[f64],r:f64,t:f64)->Vec<f64>{let a=if t>0.0{1.0-(-0.001/t).exp()}else{0.0};let mut p=v[0];v.iter().map(|&u|{p=p.max(u-r).min(p.max(u-r).min(u+r));p=p.min(u+r);p+=(u-p)*a;p}).collect()}
// field-activated branch: rate = sinh(u)/u / tau, u=(v-x)/s ; g>0 adds rate rise with |v|
fn sinh(v:&[f64],tau:f64,s:f64)->Vec<f64>{let mut x=v[0];v.iter().map(|&u|{let d=u-x;let z=(d/s).abs().min(12.0);let f=if z<1e-3{1.0}else{z.sinh()/z};
  let dx=d*(1.0-(-0.001*f/tau).exp());x+=dx;dx*1000.0*tau}).collect()}
fn creep(v:&[f64],tau:f64,s:f64)->Vec<f64>{let k=(-0.001/tau).exp();let mut x=v[0];v.iter().map(|&u|{let d=u-x;let z=(d.abs()/(2.0*s)).min(18.0);
  let n=2.0*s*(z.tanh()*k).atanh();let n=if d<0.0{-n}else{n};let dx=d-n;x+=dx;dx*1000.0}).collect()}
fn dead(v:&[f64],tau:f64,r:f64)->Vec<f64>{let a=1.0-(-0.001/tau).exp();let mut x=v[0];v.iter().map(|&u|{let d=u-x;let g=(d.abs()-r).max(0.0)*a;let dx=if d<0.0{-g}else{g};x+=dx;dx*1000.0}).collect()}
// power-law branch: rate = (|d|/s)^p / tau + floor
fn powr(v:&[f64],tau:f64,s:f64,p:f64)->Vec<f64>{let mut x=v[0];v.iter().map(|&u|{let d=u-x;let f=(1.0+(d/s).abs()).powf(p);
  let dx=d*(1.0-(-0.001*f/tau).exp());x+=dx;dx*1000.0*tau}).collect()}
fn feats(r:&Rec,spec:&str)->Vec<Vec<f64>>{
  let mut o=vec![];
  for part in spec.split('+'){let a:Vec<&str>=part.split(':').collect();
    let l=|i:usize|->Vec<f64>{a[i].split(',').map(|x|x.parse().unwrap()).collect()};
    match a[0]{
      "lin"=>for t in l(1){o.push(lag(&r.v,t/1000.0));},
      "sq"=>{let q:Vec<f64>=r.v.iter().map(|x|x*x/10.0).collect();for t in l(1){o.push(lag(&q,t/1000.0));}},
      "play"=>for rr in l(2){let p=play(&r.v,rr,l(3)[0]);for t in l(1){o.push(lag(&p,t/1000.0));}},
      "sinh"=>for t in l(1){o.push(sinh(&r.v,t/1000.0,l(2)[0]));},
      "sinhq"=>{let b=l(3)[0];let q:Vec<f64>=r.v.iter().map(|x|x+b*x*x).collect();for t in l(1){o.push(sinh(&q,t/1000.0,l(2)[0]));}},
      "pow"=>for t in l(1){o.push(powr(&r.v,t/1000.0,l(2)[0],l(3)[0]));},
      "knee"=>for k in l(2){let q:Vec<f64>=r.v.iter().map(|x|k*(1.0-(-x.max(0.0)/k).exp())).collect();for t in l(1){o.push(lag(&q,t/1000.0));}},
      // play on a saturating charge curve: kplay:taus:radii:fade:knee
      "kplay"=>{let k=l(4)[0];let q:Vec<f64>=r.v.iter().map(|x|k*(1.0-(-x.max(0.0)/k).exp())).collect();for rr in l(2){let p=play(&q,rr,l(3)[0]);for t in l(1){o.push(lag(&p,t/1000.0));}}},
      // play whose relaxation runs in the field: the element creeps at a rate growing with how far it is driven
      // creep:taus(ms):s  dx/dt = s/tau sinh((v-x)/s), exact step d' = 2 s atanh(tanh(d/2s) e^-dt/tau)
      "creep"=>for s in l(2){for t in l(1){o.push(creep(&r.v,t/1000.0,s));}},
      // creepq: on v+b v^2 ; creept: s grows with |v| ; creepc: weight by voltage (extra column v*feature)
      "creepq"=>{let b=l(3)[0];let q:Vec<f64>=r.v.iter().map(|x|x+b*x*x).collect();for s in l(2){for t in l(1){o.push(creep(&q,t/1000.0,s));}}},
      "creepc"=>for s in l(2){for t in l(1){let c=creep(&r.v,t/1000.0,s);o.push(c.iter().zip(&r.v).map(|(a,b)|a*b/8.0).collect());}},
      // creep then lag: the creeping state seen through plain lags
      "dead"=>for q in l(2){for t in l(1){o.push(dead(&r.v,t/1000.0,q));}},
      "off"=>for t in l(1){let i:Vec<f64>=r.sat.iter().map(|&b|if b>0.0{1000.0}else{0.0}).collect();o.push(lag(&i,t/1000.0));let i:Vec<f64>=r.sat.iter().map(|&b|if b<0.0{1000.0}else{0.0}).collect();o.push(lag(&i,t/1000.0));},
      "heat"=>for t in l(1){let i:Vec<f64>=(0..r.v.len()).map(|i|if i>0{((r.v[i]-r.v[i-1])*50.0).powi(2)*100.0}else{0.0}).collect();o.push(lag(&i,t/1000.0));},
      _=>panic!("{}",part)}}
  o}
fn noise(recs:&[Rec],f:&dyn Fn(usize,usize)->f64)->(f64,f64){let(mut a,mut na,mut b,mut nb)=(0.0,0.0,0.0,0.0);
  for(ri,r)in recs.iter().enumerate(){for s in r.stops.iter().filter(|s|s.abs&&s.bins[0].0==8&&s.rf.len()==100){
    let z:Vec<f64>=s.rf.iter().map(|&i|f(ri,i)).collect();for i in 1..100{a+=(z[i]-z[i-1]).powi(2)/2.0;na+=1.0;}
    let m:Vec<f64>=z.chunks(20).map(|c|c.iter().sum::<f64>()/20.0).collect();for i in 1..5{b+=(m[i]-m[i-1]).powi(2)/2.0;nb+=1.0;}}}
  ((a/na as f64).sqrt(),(b/nb as f64).sqrt())}
struct Row{rec:usize,st:usize,win:usize,y:f64,x:Vec<f64>}
fn solve(mut a:Vec<Vec<f64>>,mut b:Vec<f64>)->Vec<f64>{let n=b.len();for i in 0..n{let p=(i..n).max_by(|&x,&y|a[x][i].abs().total_cmp(&a[y][i].abs())).unwrap();a.swap(i,p);b.swap(i,p);
  for k in i+1..n{let f=a[k][i]/a[i][i];for j in i..n{let t=a[i][j];a[k][j]-=f*t;}b[k]-=f*b[i];}}
  for i in(0..n).rev(){for j in i+1..n{b[i]-=a[i][j]*b[j];}b[i]/=a[i][i];}b}
fn fit(rows:&[&Row],lam:f64)->Vec<f64>{let n=rows[0].x.len();let mut w=vec![0.0;n];
  for it in 0..8{let mut g=vec![vec![0.0;n];n];let mut b=vec![0.0;n];
    for r in rows{let mut q=wt(r.win);q*=q;if it>0{let e=(r.y-r.x.iter().zip(&w).map(|(a,b)|a*b).sum::<f64>()).abs()*wt(r.win);if e>1000.0{q*=1000.0/e;}}
      for i in 0..n{b[i]+=q*r.x[i]*r.y;for j in 0..=i{g[i][j]+=q*r.x[i]*r.x[j];}}}
    for i in 0..n{for j in 0..i{g[j][i]=g[i][j];}}
    for i in 0..n{g[i][i]*=1.0+lam;g[i][i]+=1e-9;}
    w=solve(g,b);}
  w}
fn table(name:&str,e:&[(usize,usize,f64)])->f64{ // rec,win,err
  let mut s=format!("{:<46}",name);let mut tot=0.0;
  for j in 0..12{let mut x:Vec<f64>=e.iter().filter(|q|q.1==j).map(|q|q.2.abs()).collect();x.sort_by(f64::total_cmp);let n=x.len();if n==0{s+="       n/a";continue;}
    let rms=(x.iter().map(|a|a*a).sum::<f64>()/n as f64).sqrt();tot+=WT[j]*rms;s+=&format!(" {:5.0}/{:5.0}/{:5.0}",x[n/2],rms,x[n-1]);}
  println!("{s}  T{tot:.0}");tot}
fn main(){
  let av:Vec<String>=env::args().skip(1).collect();let verbose=env::var("VERB").is_ok();let lam:f64=env::var("LAM").ok().and_then(|x|x.parse().ok()).unwrap_or(1e-3);
  let names=env::var("RECS").unwrap_or("casesA,casesB,casesR,spike1,9,10,11,12,V1,X1,Y1,Z1".into());
  let hs:Vec<_>=names.split(',').map(|n|{let n=n.to_string();thread::spawn(move||load(&n))}).collect();
  let recs:Arc<Vec<Rec>>=Arc::new(hs.into_iter().map(|h|h.join().unwrap()).collect());
  println!("stops: {}",recs.iter().map(|r|format!("{} {}",r.name,r.stops.len())).collect::<Vec<_>>().join(", "));
  println!("held-out error nA, median/rms/worst per stop, by ms after LOW came back: 2-5 5-15 15-30 30-60 60-100 100-200 200-400 400-800 | absolute: end of long stops, SHORT stops 5-30, 30-100, 100-400");
  let only=env::var("CV").map_or(false,|c|c=="new");
  for b in 0..2{let mut e=vec![];for(ri,r)in recs.iter().enumerate(){let m=if b==0{&r.fw}else{&r.hys};
      let ab=|k:&[usize]|avg(&r.raw,k)-avg(&r.zero,k)-avg(m,k);
      let mut en:Vec<f64>=r.stops.iter().filter(|s|s.abs&&s.bins[0].0==8).map(|s|ab(&s.rf)).collect();en.sort_by(f64::total_cmp);let md=if en.is_empty(){0.0}else{en[en.len()/2]};
      for s in &r.stops{let z=if s.abs{md}else{avg(&r.raw,&s.rf)-avg(m,&s.rf)};for(j,k)in &s.bins{e.push((ri,*j,if s.abs{ab(k)-z}else{avg(&r.raw,k)-avg(m,k)-z}));}}}
    if only{e.retain(|q:&(usize,usize,f64)|q.0>=8);}
    table(if b==0{"BOARD now"}else{"BOARD with cal hys 1 (not held out)"},&e);
    if verbose{for(ri,r)in recs.iter().enumerate(){let q:Vec<_>=e.iter().filter(|x|x.0==ri).cloned().collect();table(&format!("   {}",r.name),&q);}}}
  let q=noise(&recs,&|r,i|recs[r].raw[i]);println!("noise at rest nA, 1 ms / 20 ms: raw {:.0}/{:.0}",q.0,q.1);
  let q=noise(&recs,&|r,i|recs[r].raw[i]-recs[r].fw[i]);println!("   board model {:.0}/{:.0}",q.0,q.1);
  let jobs=Arc::new(av);let next=Arc::new(std::sync::atomic::AtomicUsize::new(0));
  let th:Vec<_>=(0..6).map(|_|{let(recs,jobs,next)=(recs.clone(),jobs.clone(),next.clone());thread::spawn(move||loop{
    let q=next.fetch_add(1,std::sync::atomic::Ordering::SeqCst);if q>=jobs.len(){break;}let spec=&jobs[q];
    let mut rows=vec![];let mut all_f=vec![];
    for(ri,r)in recs.iter().enumerate(){let f=feats(r,spec);let ya:Vec<f64>=(0..r.v.len()).map(|i|r.raw[i]-r.slow[i]-r.zero[i]).collect();
      let ens:Vec<&Stop>=r.stops.iter().filter(|s|s.abs&&s.bins[0].0==8).collect();let ne=ens.len().max(1) as f64;
      let mut em:Vec<f64>=ens.iter().map(|s|avg(&ya,&s.rf)).collect();em.sort_by(f64::total_cmp);let my=if em.is_empty(){0.0}else{em[em.len()/2]};
      let mx:Vec<f64>=f.iter().map(|c|ens.iter().map(|s|avg(c,&s.rf)).sum::<f64>()/ne).collect();let y:Vec<f64>=r.raw.iter().zip(&r.slow).map(|(a,b)|a-b).collect();
      for(si,s)in r.stops.iter().enumerate(){if s.abs{for(j,k)in &s.bins{rows.push(Row{rec:ri,st:si,win:*j,y:avg(&ya,k)-my,x:f.iter().zip(&mx).map(|(c,z)|avg(c,k)-z).collect()});}continue;}
        let y0=avg(&y,&s.rf);let x0:Vec<f64>=f.iter().map(|c|avg(c,&s.rf)).collect();
        for(j,k)in &s.bins{rows.push(Row{rec:ri,st:si,win:*j,y:avg(&y,k)-y0,x:f.iter().zip(&x0).map(|(c,z)|avg(c,k)-z).collect()});}}
      if verbose{all_f.push(f);}}
    let mut e=vec![];let mut big=vec![];
    let cv=env::var("CV").unwrap_or("rec".into());let nf=if cv=="rec"{recs.len()}else if cv=="in"{1}else if cv=="new"{2}else{5};
    let grp=|r:&Row|->usize{if cv=="rec"{r.rec}else if cv=="in"{0}else if cv=="new"{(r.rec<8) as usize}else{(r.st/4+r.rec)%5}};
    for t in 0..nf{if cv=="new"&&t==1{continue;}let tr:Vec<&Row>=rows.iter().filter(|r|cv=="in"||grp(r)!=t).collect();let w=fit(&tr,lam);
      let mut md=vec![0.0;recs.len()];for i in 0..recs.len(){let mut q:Vec<f64>=rows.iter().filter(|r|r.rec==i&&r.win==8).map(|r|r.y-r.x.iter().zip(&w).map(|(a,b)|a*b).sum::<f64>()).collect();q.sort_by(f64::total_cmp);if !q.is_empty(){md[i]=q[q.len()/2];}}
      for r in rows.iter().filter(|r|grp(r)==t){let z=r.y-r.x.iter().zip(&w).map(|(a,b)|a*b).sum::<f64>()-if r.win>=8{md[r.rec]}else{0.0};e.push((r.rec,r.win,z));big.push((z,r.rec,r.st,r.win));}}
    let all:Vec<&Row>=rows.iter().collect();let w=fit(&all,lam);
    let o=std::io::stdout();let _g=o.lock();table(spec,&e);
    if verbose{for(ri,r)in recs.iter().enumerate(){let q:Vec<_>=e.iter().filter(|x|x.0==ri).cloned().collect();table(&format!("   {}",r.name),&q);}
      let q=noise(&recs,&|r,i|recs[r].raw[i]-recs[r].slow[i]-all_f[r].iter().zip(&w).map(|(c,a)|c[i]*a).sum::<f64>());println!("   noise at rest {:.0}/{:.0}",q.0,q.1);
      println!("   weights {}",w.iter().map(|x|format!("{:.0}",x)).collect::<Vec<_>>().join(","));
      if let Ok(p)=env::var("DUMP"){let mut t=String::new();for b in &big{let r=&recs[b.1];let s=&r.stops[b.2];t+=&format!("{},{},{},{:.0},{:.3},{},{}\n",r.name,b.2,b.3,b.0,s.v,s.rf[0],s.bins[0].1[0]);}fs::write(p,t).unwrap();}
      big.retain(|b|b.3>=3);big.sort_by(|a,b|b.0.abs().total_cmp(&a.0.abs()));
      for b in big.iter().take(25){let s=&recs[b.1].stops[b.2];println!("   {} stop {} win {:?} err {:.0}  at {:.2} V dv {:.2}",recs[b.1].name,b.2,b.3,b.0,s.v,s.dv);}}
  })}).collect();for t in th{t.join().unwrap();}
}
