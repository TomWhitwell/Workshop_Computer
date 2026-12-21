export const HEADER = [0x7d,0x41,0x53,0x54,8];
export function message(type,seq,payload=[]){return new Uint8Array([0xf0,...HEADER,type,seq&127,...payload,0xf7]);}
export function controlsPayload({bpm10,mute,solo,delay,delayMode=0,delayTime=0,autoPan=0}){if(!Number.isInteger(bpm10)||(bpm10!==0&&(bpm10<400||bpm10>2400))||mute<0||mute>63||solo<0||solo>63||!Number.isInteger(delay)||delay<0||delay>100||![0,1].includes(autoPan)||!validDelayTime(delayMode,delayTime))throw Error('Invalid controls');return [bpm10&127,bpm10>>7,mute,solo,delay,delayMode,delayTime&127,delayTime>>7,autoPan];}
export function parseStatus(bytes){
 const b=Array.from(bytes);if(b.length!==127||b[0]!==240||b.at(-1)!==247||HEADER.some((v,i)=>v!==b[i+1])||b[6]!==65||b.slice(1,-1).some(v=>v>127))return null;
 let p=7;const read=n=>{let v=0,m=1;while(n--){v+=b[p++]*m;m*=128;}return v;};
 const s={seq:read(1),ack:read(1),flags:read(1),source:read(1),mute:read(1),solo:read(1),audible:read(1),bpm10:read(2),actualBpm10:read(2),step:read(4),elapsed:read(3),period:read(3),swing:read(3),generation:read(3),filter:read(2),decay:read(2),heat:read(2),delay:read(1),underruns:read(3),midiOverflows:read(3),result:read(1),delayMode:read(1),delayTime:read(2),delayUnits:read(1),scale:read(1),autoPan:read(1),tracks:[]};
 for(let i=0;i<6;i++)s.tracks.push({length:read(1),kind:read(1),pattern:read(5),pan:read(2),send:read(1),mixFlags:read(1),level:read(1)});
 if(p!==b.length-1||s.source>2||s.autoPan>1||s.scale>5||s.mute>63||s.solo>63||s.audible>63||s.delay>100||!validDelayTime(s.delayMode,s.delayTime)||![9,12,18,24].includes(s.delayUnits)||s.period<1||s.tracks.some(t=>t.length<1||t.length>32||t.kind>13||t.pan>200||t.send>100||t.mixFlags>7||t.level>100||t.pattern>0xffffffff))return null;
 s.running=!!(s.flags&1);s.busy=!!(s.flags&2);return s;
}
export const PATCH_BYTES=158;
export function checksum(bytes){let h=2166136261;for(const b of bytes)h=Math.imul(h^b,16777619)>>>0;return h;}
export function validatePatchData(data,legacy=false){
 if(!Array.isArray(data)||![117,141,150,151,152,PATCH_BYTES].includes(data.length)||data.some(b=>!Number.isInteger(b)||b<0||b>127))throw Error('Invalid patch data.');
 let at=0;const read=n=>{let v=0;for(let i=0;i<n;i++){const b=data[at++];if(i===4&&b>15)throw Error('Invalid patch number.');v+=b*2**(7*i);}return v;};
 if(!read(5))throw Error('Invalid patch seed.');
 for(let i=0;i<6;i++){if(!read(5)||!read(5)||!read(5))throw Error('Invalid voice seed.');if(read(1)>5||read(1)>5)throw Error('Invalid voice role.');}
 const controls={bpm10:read(2),mute:read(1),solo:read(1),delay:read(1)};controlsPayload(controls);
 const mix=[];if(data.length!==117)for(let i=0;i<6;i++){const pan=read(2),send=read(1),flags=read(1),level=data.length>=150?read(1):0;if(pan>200||send>100||flags>(data.length>=150?7:3)||level>100)throw Error('Invalid voice mix.');mix.push({pan,send,flags,level});}
 if(data.length>=150){controls.delayMode=read(1);controls.delayTime=read(2);controlsPayload(controls);}
 const scale=data.length>=151?read(1):0;if(scale>6)throw Error('Invalid scale.');
 controls.autoPan=data.length>=152?read(1):0;controlsPayload(controls);
 const density=data.length===PATCH_BYTES?Array.from({length:6},()=>read(1)):Array(6).fill(0);if(density.some(v=>v>33))throw Error('Invalid density.');
 const expected=checksum(data.slice(0,at));if(read(5)!==expected)throw Error('Patch checksum does not match.');
 return {data:[...data],controls,mix,scale,density};
}
export function parsePatch(bytes){
 const b=Array.from(bytes);if(b.length!==PATCH_BYTES+9||b[0]!==240||b.at(-1)!==247||HEADER.some((v,i)=>v!==b[i+1])||b[6]!==66)return null;
 try{return {seq:b[7],...validatePatchData(b.slice(8,-1))};}catch{return null;}
}
export function patchDocument(data){validatePatchData(data);return {format:'asterisk-workshop-patch',version:6,engine:'asterisk-1.3',data:[...data]};}
export function readPatchDocument(text){
 if(text.length>8192)throw Error('Patch file is too large.');let file;
 try{file=JSON.parse(text);}catch{throw Error('This is not a valid patch file.');}
 if(file?.format!=='asterisk-workshop-patch')throw Error('Use an Asterisk patch file.');
 const size=file.version===1&&file.engine==='internal-03'?117:file.version===2&&file.engine==='internal-04'?141:file.version===3&&['asterisk-1.1','internal-05'].includes(file.engine)?150:file.version===4&&file.engine==='internal-07'?151:file.version===5&&['asterisk-1.2','internal-08'].includes(file.engine)?152:file.version===6&&['asterisk-1.3','internal-09'].includes(file.engine)?PATCH_BYTES:0;
 if(!size||file.data?.length!==size)throw Error('Use a compatible Asterisk patch file.');
 return validatePatchData(file.data);
}

export function mixPayload(lane,field,value,generation){
 if(!Number.isInteger(lane)||lane<0||lane>5||!Number.isInteger(field)||field<0||field>2||!Number.isInteger(value)||value<0||value>(field===0?200:100)||!Number.isInteger(generation)||generation<0||generation>0x1fffff)throw Error('Invalid voice mix.');
 return [lane,field,value&127,value>>7,generation&127,(generation>>7)&127,(generation>>14)&127];
}

export function validDelayTime(mode,time){return Number.isInteger(time)&&(mode===0?time>=0&&time<=8:mode===1&&time>=20&&time<=1000);}

export const scaleNames=['Minor pentatonic','Major pentatonic','Dorian','Phrygian','Hirajoshi','Lydian'];
export function scalePayload(scale,generation){
 if(!Number.isInteger(scale)||scale<0||scale>5||!Number.isInteger(generation)||generation<0||generation>0x1fffff)throw Error('Invalid scale.');
 return [scale,generation&127,(generation>>7)&127,(generation>>14)&127];
}

export function densityPayload(lane,count,generation){
 if(!Number.isInteger(lane)||lane<0||lane>5||!Number.isInteger(count)||count<0||count>32||!Number.isInteger(generation)||generation<0||generation>0x1fffff)throw Error('Invalid density.');
 return [lane,count,generation&127,(generation>>7)&127,(generation>>14)&127];
}
export function hitCount(pattern){let n=0;for(let p=pattern>>>0;p;p=(p&(p-1))>>>0)n++;return n;}
