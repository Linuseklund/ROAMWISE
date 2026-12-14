export async function localSave(url:string,options:RequestInit={}){
 const draft=url==='/api/trip';
 const key=draft?'roamwise:current':'roamwise:saved';
 const data=JSON.parse(localStorage.getItem(key)||(draft?'{"revision":0}':'{"routes":[]}'));
 if(url.includes('?share'))return Response.json({error:'Öppna delningslänken på den ursprungliga webbplatsen.'},{status:404});
 if(!options.body)return Response.json(data);
 const body=JSON.parse(String(options.body));
 if(draft){
  if(body.revision!==data.revision)return Response.json({error:'Ladda om för att läsa den senaste turen.'},{status:409});
  data.state=body.state;data.revision++;
  localStorage.setItem(key,JSON.stringify(data));return Response.json({revision:data.revision});
 }
 const id=crypto.randomUUID();
 data.routes.unshift({...body,id,shared:false});localStorage.setItem(key,JSON.stringify(data));return Response.json({id});
}
