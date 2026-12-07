'use strict';
// Chỉ quan sát snapshot từ C++. Các frame là bản sao phục vụ học thuật toán.
(() => {
  const el = id => document.getElementById(id);
  const create = (tag, cls, text) => { const n=document.createElement(tag); if(cls)n.className=cls; if(text!==undefined)n.textContent=text; return n; };
  const button = (text, fn, cls='button secondary') => { const b=create('button',cls,text); b.type='button'; b.addEventListener('click',fn); return b; };
  const names=['Mảng 2 chiều','BST lịch phòng','Sắp xếp & tìm kiếm','Queue thường','Heap VIP','Danh sách liên kết','Stack hoàn tác','Heap dịch vụ'];
  const keys=['matrix','bst','search','queue','vip','history','stack','services'];
  const metadata={
    matrix:['Mảng 2 chiều · tầng × phòng','Mỗi ô là một Room. Chỉ số bắt đầu từ 0; chọn tầng và vị trí để quan sát phép truy cập trực tiếp.','O(1)','Room rooms[3][6];\nrooms[floor - 1][position - 1]'],
    bst:['BST · tìm khoảng ngày giao nhau','Cây thật của từng phòng, khóa (ngày nhận, ID). maxOut là ngày trả lớn nhất trong cây con; nét nối L/R là con trái/phải.','Xấu nhất O(B)','if (!node || maxOut <= start) return false;\nif (intersects(left)) return true;\nif (in < end && start < out) return true;\nif (in >= end) return false;\nreturn intersects(right);'],
    search:['Sắp xếp rồi tìm cận dưới','Merge sort theo (loại, giá, mã), sau đó binary search phần tử đầu tiên có khóa ≥ (loại, giá tối thiểu). Đây là bước tìm cận; kiểm tra trống được thực hiện riêng bằng BST.','O(R log R) + O(log R)','mergeSort(rooms, type, price, id);\nlo = 0; hi = n;\nwhile (lo < hi) {\n  mid = (lo + hi) / 2;\n  if (key[mid] < target) lo = mid + 1;\n  else hi = mid;\n}\nreturn lo;'],
    queue:['Queue thường · vào cuối, ra đầu','Các nút nằm đúng thứ tự của queue liên kết C++. FRONT lấy ra; REAR thêm vào. Chạy thử chỉ thay đổi bản sao.','Enqueue / dequeue O(1)','enqueue: tail.next = newNode; tail = newNode;\ndequeue: old = head; head = head.next;\nif (!head) tail = nullptr;\ndelete old;'],
    vip:['Max-heap · ưu tiên khách VIP','Xem đồng thời cây và mảng heap gốc. Mức ưu tiên lớn hơn thắng; bằng mức thì sequence nhỏ hơn thắng. Mảng heap không phải danh sách đã sắp xếp.','Push / pop O(log Q)','higher(a,b):\n a.priority > b.priority ||\n (a.priority == b.priority && a.sequence < b.sequence)\n\npop: root = last; siftDown(root);\npush: append; siftUp(last);'],
    history:['Danh sách liên kết · lịch sử khách','HEAD trỏ tới lượt đặt mới nhất. Mũi tên next giữ nguyên cả lượt đã hủy. Tìm điện thoại bằng cách đi qua từng nút, khớp chính xác.','Tra cứu O(N)','for (Booking* p = head; p; p = p->next)\n  if (strcmp(p->phone, phone) == 0)\n    show(p);'],
    stack:['Stack · lần hủy gần nhất ở đỉnh','Các nút từ TOP xuống đáy đúng thứ tự hoàn tác trong C++. Bước pop minh họa cả kiểm tra xung đột: nếu phòng đã bị đặt lại, đỉnh stack được giữ nguyên.','Push / pop O(1) + kiểm tra BST','b = top->booking;\nif (!available(b.room, b.in, b.out)) return;\ninsertBookingNode(b); b.active = true;\nold = top; top = top->next; delete old;'],
    services:['Max-heap · yêu cầu dịch vụ','Độ khẩn được lưu thành priority trong snapshot. Gốc là yêu cầu xử lý tiếp theo; cùng độ khẩn thì yêu cầu đến trước được ưu tiên.','Push / pop O(log S)','pop: result = heap[0];\nheap[0] = heap[--size];\nwhile (child higher than parent)\n  swap(parent, higherChild);']
  };
  let snapshot=null, kind='bst', frames=[], cursor=0, timer=null, selected=null, version=0, loadedSource=null;
  const clone = x => JSON.parse(JSON.stringify(x));
  const day = text => Math.round((Date.parse(text+'T00:00:00Z')-Date.UTC(2000,0,1))/86400000);
  const iso = d => new Date(Date.UTC(2000,0,1)+d*86400000).toISOString().slice(0,10);
  const higher=(a,b)=>a.priority>b.priority || (a.priority===b.priority && a.sequence<b.sequence);
  const money=n=>new Intl.NumberFormat('vi-VN').format(n)+' ₫';
  function stop(){clearInterval(timer);timer=null;el('lab-play').textContent='Tự chạy';}
  function field(id,label,type,value,options){
    const wrap=create('div','field'),l=create('label','',label);l.htmlFor=id;
    const input=create(options?'select':'input'); input.id=id;
    if(options)options.forEach(([v,t])=>{const o=create('option','',t);o.value=v;input.append(o);});
    else input.type=type;
    input.value=String(value);wrap.append(l,input);el('lab-controls').append(wrap);return input;
  }
  function choose(key){stop();kind=key;selected=null;keys.forEach(k=>el('lab-tab-'+k).setAttribute('aria-pressed',String(k===kind)));controls();build();}
  function controls(){
    el('lab-controls').replaceChildren();const m=metadata[kind];el('lab-title').textContent=m[0];el('lab-description').textContent=m[1];el('lab-complexity').textContent=m[2];el('lab-code').textContent=m[3];
    if(!snapshot)return;
    if(kind==='matrix') {field('lab-floor','Tầng','number',1).setAttribute('min','1');field('lab-col','Vị trí phòng','number',3).setAttribute('min','1');}
    if(kind==='bst'){
      const active=snapshot.trees.find(t=>t.nodes.length);
      field('lab-room','Chọn phòng','',active?active.roomId:101,snapshot.trees.map(t=>[t.roomId,`Phòng ${t.roomId} · ${t.nodes.length} nút`]));
      const first=active?.nodes[0];const start=first?iso(first.start+1):localISO(new Date());
      field('lab-start','Ngày nhận cần tìm','date',start);field('lab-end','Ngày trả cần tìm','date',iso(day(start)+1));
    }
    if(kind==='search'){field('lab-type','Loại cần tìm','',2,[[1,'Standard'],[2,'Deluxe'],[3,'Suite']]);field('lab-price','Giá tối thiểu (₫)','number',1000000);}
    if(kind==='history')field('lab-phone','Điện thoại cần tìm','text',snapshot.history[0]?.phone||'0900000000');
    if(['queue','vip','services'].includes(kind))field('lab-operation','Thao tác mô phỏng','', 'pop', [['pop',kind==='queue'?'Lấy ở đầu (dequeue)':'Lấy đỉnh (pop)'],['push',kind==='queue'?'Thêm ở cuối (enqueue)':'Thêm nút (push)']]);
    if(['vip','services'].includes(kind))field('lab-priority','Ưu tiên nút mới','',5,[[1,'1'],[2,'2'],[3,'3'],[4,'4'],[5,'5']]);
    el('lab-controls').append(button('Chuẩn bị các bước',build,'button primary'));
    el('lab-controls').querySelectorAll('input,select').forEach(n=>n.addEventListener('change',build));
  }
  function frame(items,text,active=[],found=[],extra={}){frames.push({items:['queue','vip','services','stack','search'].includes(kind)?clone(items):items,text,active:[...active],found:[...found],...extra});}
  function build(){
    stop();frames=[];cursor=0;selected=null;el('lab-detail').textContent='Chọn một phần tử trên sơ đồ.';if(!snapshot){render();return;}
    const fail=text=>{frame([],text);render();};
    if(kind==='matrix'){
      const a=snapshot.rooms;frame(a,'Mảng gồm 3 hàng × 6 cột. Mỗi phần tử có một địa chỉ chỉ số xác định.');
      const f=Number(el('lab-floor').value),c=Number(el('lab-col').value);
      if(!Number.isInteger(f)||!Number.isInteger(c)||f<1||f>3||c<1||c>6){frame(a,'Chỉ số ngoài phạm vi: tầng 1–3, vị trí 1–6.');}
      else {const p=a.find(r=>r.row===f-1&&r.col===c-1);frame(a,`Chọn hàng ${f-1}: tầng ${f}.`,a.filter(r=>r.row===f-1).map(r=>r.id));frame(a,`rooms[${f-1}][${c-1}] là phòng ${p.id}. Độ lệch khi trải phẳng: (${f-1} × 6 + ${c-1}) × sizeof(Room).`,[],[p.id]);}
    } else if(kind==='bst'){
      const t=snapshot.trees.find(t=>t.roomId===Number(el('lab-room').value));const a=t.nodes;const s=day(el('lab-start').value),e=day(el('lab-end').value);
      if(!Number.isFinite(s)||!Number.isFinite(e)||s>=e||s<0||e>36889)return fail('Chọn khoảng ngày hợp lệ trong 2000–2100, ngày trả sau ngày nhận.');
      const byId=new Map(a.map(n=>[n.id,n]));const extra={root:t.root};frame(a,`Bắt đầu từ root ${t.root?'#'+t.root:'= nullptr'}, tìm giao với [${el('lab-start').value}, ${el('lab-end').value}).`,[],[],extra);
      const work=t.root?[{id:t.root,phase:0}]:[];let hit=false;
      while(work.length){const job=work.pop(),n=byId.get(job.id);
        if(!job.phase){frame(a,`Xét #${n.id}: maxOut = ${iso(n.maxOut)}.`,[n.id],[],extra);
          if(n.maxOut<=s){frame(a,`Cắt toàn bộ cây con #${n.id}: maxOut ≤ ngày nhận cần tìm.`,[n.id],[],extra);continue;}
          work.push({id:n.id,phase:1});if(n.left)work.push({id:n.left,phase:0});
        }else{
          if(n.start<e&&s<n.end){frame(a,`Có giao nhau tại #${n.id}: ${n.checkIn} < ${el('lab-end').value} và ${el('lab-start').value} < ${n.checkOut}. Phòng bận.`,[],[n.id],extra);hit=true;break;}
          frame(a,`#${n.id} không giao nhau. ${n.start>=e?'Ngày nhận của nút ≥ ngày trả cần tìm: bỏ nhánh phải.':'Tiếp tục nhánh phải.'}`,[n.id],[],extra);
          if(n.start<e&&n.right)work.push({id:n.right,phase:0});
        }
      }
      if(!hit)frame(a,'Không có khoảng giao nhau. Phòng trống trong khoảng ngày đã nhập.',[],[],extra);
    } else if(kind==='search'){
      const a=clone(snapshot.rooms);const type=Number(el('lab-type').value),price=Number(el('lab-price').value);
      if(!Number.isFinite(price)||price<0||price>1e9)return fail('Giá cần nằm trong khoảng 0 đến 1 tỷ đồng.');
      frame(a,'Mảng ban đầu theo thứ tự tầng × phòng.');
      const less=(x,y)=>x.type!==y.type?x.type<y.type:x.price!==y.price?x.price<y.price:x.id<y.id;
      function merge(lo,hi){if(hi-lo<2)return;const mid=Math.floor((lo+hi)/2);merge(lo,mid);merge(mid,hi);const temp=[];let i=lo,j=mid;while(i<mid||j<hi)temp.push(j>=hi||(i<mid&&less(a[i],a[j]))?a[i++]:a[j++]);a.splice(lo,hi-lo,...temp);frame(a,`Trộn hai đoạn [${lo}, ${mid}) và [${mid}, ${hi}) thành đoạn có thứ tự.`,temp.map(x=>x.id));}merge(0,a.length);
      let lo=0,hi=a.length;frame(a,'Mảng đã sắp theo (loại, giá, mã). Bắt đầu tìm cận dưới với đoạn [lo, hi).');
      while(lo<hi){const mid=Math.floor((lo+hi)/2),n=a[mid],smaller=n.type<type||(n.type===type&&n.price<price);
        frame(a,`lo=${lo}, hi=${hi}, mid=${mid}. Khóa (${n.type}, ${money(n.price)}) ${smaller?'<':'≥'} (${type}, ${money(price)}): ${smaller?'lo = mid + 1':'hi = mid'}.`,[n.id],[],{lo,hi,mid});if(smaller)lo=mid+1;else hi=mid;}
      frame(a,lo<a.length?`Cận dưới ở index ${lo}, phòng ${a[lo].id}.${a[lo].type!==type?' Đã sang loại kế tiếp: không còn phòng thuộc loại cần tìm đạt cận giá này.':''}`:'Cận dưới = n: không còn phần tử đạt khóa yêu cầu.',[],lo<a.length?[a[lo].id]:[],{lo,hi});
    } else if(kind==='history'){
      const a=snapshot.history,phone=el('lab-phone').value,found=[];frame(a,`Bắt đầu từ HEAD; tìm chính xác số điện thoại “${phone}”.`);
      a.forEach((n,i)=>{const match=n.phone===phone;if(match)found.push(n.id);if(i<120)frame(a,`Nút #${n.id}: ${n.phone} ${match?'khớp, ghi nhận':'không khớp'}. next = ${a[i+1]?'#'+a[i+1].id:'nullptr'}.`,[n.id],found);});frame(a,`Đã tới nullptr. Tìm thấy ${found.length} lượt, bao gồm cả lượt đã hủy.${a.length>120?' Nhật ký chi tiết giới hạn 120 nút đầu; kết quả vẫn tính toàn bộ danh sách.':''}`,[],found);
    } else if(kind==='queue'){
      const a=clone(snapshot.queue);frame(a,'FRONT ở bên trái, REAR ở bên phải. Thứ tự lấy ra là thứ tự đến.');
      if(el('lab-operation').value==='push'){const n={id:'mới',guest:'Khách mô phỏng',priority:0,sequence:Math.max(0,...a.map(x=>x.sequence))+1};frame(a,'Cấp phát một WaitNode mới; next = nullptr.');a.push(n);frame(a,a.length===1?'Queue rỗng: head = tail = newNode.':'tail.next = newNode; tail = newNode.',[],[n.id]);}
      else if(a.length){const n=a[0];frame(a,`Lấy #${n.id} tại FRONT.`,[n.id]);a.shift();frame(a,a.length?`head = head.next → #${a[0].id}; giải phóng nút #${n.id}.`:'Nút cuối đã ra: head = tail = nullptr.',[],a.length?[a[0].id]:[]);}
      else frame(a,'Queue rỗng: không có phần tử để lấy ra.');
    } else if(kind==='stack'){
      const a=clone(snapshot.stack);frame(a,'TOP ở trên cùng, trỏ đến lần hủy gần nhất.');
      if(a.length){const top=a[0];frame(a,`Kiểm tra phòng ${top.roomId} của lượt #${top.id} trước khi hoàn tác.`,[top.id]);const conflict=snapshot.history.find(n=>n.active&&n.roomId===top.roomId&&n.start<top.end&&top.start<n.end);
        if(conflict)frame(a,`Giao với lượt #${conflict.id}. Không pop: giữ nguyên TOP và toàn bộ stack.`,[top.id]);
        else{frame(a,`Phòng còn trống. Nghiệp vụ sẽ thêm #${top.id} lại vào BST và đặt active = true.`,[top.id]);a.shift();frame(a,`Mô phỏng pop #${top.id}: TOP = ${a[0]?'#'+a[0].id:'nullptr'}. Dữ liệu thật chưa thay đổi.`,[],a[0]?[a[0].id]:[]);}}
      else frame(a,'Stack rỗng. Sau khi hủy một lượt đặt thật, tải lại để thấy nút được push vào TOP.');
    } else {
      const a=clone(snapshot[kind]);frame(a,'Cây và mảng là hai cách nhìn cùng một heap; chỉ số cha = floor((i−1)/2).');
      if(el('lab-operation').value==='push'){
        const n={id:'mới',priority:Number(el('lab-priority').value),sequence:Math.max(0,...a.map(x=>x.sequence))+1,guest:'Nút mô phỏng'};a.push(n);let i=a.length-1;frame(a,`Thêm nút mới ở cuối mảng, index ${i}.`,[n.id]);
        while(i>0){const p=Math.floor((i-1)/2);frame(a,`So sánh con index ${i} với cha index ${p}; ưu tiên bằng nhau xét sequence.`,[a[i].id,a[p].id]);if(!higher(a[i],a[p]))break;[a[i],a[p]]=[a[p],a[i]];i=p;frame(a,'Con có ưu tiên cao hơn: hoán đổi và tiếp tục đi lên.',[n.id]);}frame(a,'Sift-up hoàn tất; tính chất max-heap được bảo toàn.',[],[n.id]);
      } else if(a.length){const removed=a[0];frame(a,`Gốc #${removed.id} được lấy ra đầu tiên.`,[removed.id]);const last=a.pop();if(a.length)a[0]=last;frame(a,a.length?'Đưa nút cuối lên gốc, giảm size đi 1.':'Heap trở thành rỗng.',a.length?[a[0].id]:[]);let i=0;
        while(i<a.length){let best=i;const l=2*i+1,r=l+1;if(l<a.length&&higher(a[l],a[best]))best=l;if(r<a.length&&higher(a[r],a[best]))best=r;frame(a,`Tại index ${i}: so sánh cha với con trái ${l} và con phải ${r}; chọn index ${best}.`,[i,l,r].filter(k=>k<a.length).map(k=>a[k].id));if(best===i)break;[a[i],a[best]]=[a[best],a[i]];i=best;frame(a,'Đổi cha với con có ưu tiên cao nhất; tiếp tục sift-down.',[a[i].id]);}frame(a,'Pop hoàn tất. Gốc mới là yêu cầu tiếp theo.',[],a.length?[a[0].id]:[]);
      }else frame(a,'Heap rỗng. Chọn “Thêm nút” để xem bước khởi tạo.');
    }
    render();
  }
  const labels={arrayIndex:'Index trong mảng',parentIndex:'Index cha',leftIndex:'Index con trái',rightIndex:'Index con phải',id:'ID',roomId:'Phòng',floor:'Tầng',row:'Chỉ số hàng',col:'Chỉ số cột',type:'Loại',price:'Giá / đêm',guest:'Khách',phone:'Điện thoại',checkIn:'Ngày nhận',checkOut:'Ngày trả',start:'Ngày nhận (số)',end:'Ngày trả (số)',maxOut:'maxOut',left:'Con trái',right:'Con phải',next:'next',active:'Hiệu lực',priority:'Ưu tiên',sequence:'Thứ tự đến',kind:'Dịch vụ',note:'Ghi chú'};
  function detail(n){selected=n.id;const dl=create('dl');Object.entries(n).forEach(([k,v])=>{dl.append(create('dt','',labels[k]||k),create('dd','',k==='maxOut'?`${iso(v)} (${v})`:String(v)));});el('lab-detail').replaceChildren(dl);el('lab-canvas').querySelectorAll('[data-node-id]').forEach(b=>b.classList.toggle('selected',b.dataset.nodeId===String(n.id)));}
  function node(n,f,index){
    const b=button('',()=>{
      const i=f.items.findIndex(x=>x.id===n.id);
      if(['vip','services'].includes(kind))detail({...n,arrayIndex:i,parentIndex:i?Math.floor((i-1)/2):'không có',leftIndex:2*i+1<f.items.length?2*i+1:'không có',rightIndex:2*i+2<f.items.length?2*i+2:'không có'});
      else if(['queue','history','stack'].includes(kind))detail({...n,next:f.items[i+1]?.id??0});
      else detail(n);
    },'lab-node');b.dataset.nodeId=n.id;
    b.classList.toggle('current',f.active.includes(n.id));b.classList.toggle('found',f.found.includes(n.id));b.classList.toggle('selected',selected===n.id);
    b.append(create('small','',index!==undefined?`[${index}]`:'Booking node'),create('strong','',['matrix','search'].includes(kind)?`Phòng ${n.id}`:`#${n.id}`));
    if(['matrix','search'].includes(kind))b.append(create('small','',`${['','Standard','Deluxe','Suite'][n.type]} · ${money(n.price)}`));
    else if(kind==='bst')b.append(create('small','',`${n.checkIn.slice(5)} → ${n.checkOut.slice(5)}`),create('small','',`maxOut ${iso(n.maxOut).slice(5)}`));
    else if(['vip','services'].includes(kind))b.append(create('small','',`Ưu tiên ${n.priority} · seq ${n.sequence}`));
    else b.append(create('small','',(n.guest||'').slice(0,25)),create('small','',n.roomId?`Phòng ${n.roomId} · ${n.active?'hiệu lực':'đã hủy'}`:`seq ${n.sequence}`));
    b.setAttribute('aria-label',`${[...b.children].map(x=>x.textContent).join(', ')}. Xem chi tiết`);return b;
  }
  function tree(a,f,heap){
    const box=create('div','lab-tree'),svg=document.createElementNS('http://www.w3.org/2000/svg','svg');box.append(svg);const positions=new Map(),byId=new Map(a.map(x=>[x.id,x]));
    const jobs=heap?(a.length?[{id:a[0].id,depth:0,index:0}]:[]):(f.root?[{id:f.root,depth:0}]:[]),levels=[];let head=0;
    while(head<jobs.length&&head<120){const j=jobs[head++],n=byId.get(j.id);if(!n)continue;(levels[j.depth]??=[]).push(j);const children=heap?[a[2*j.index+1]?.id,a[2*j.index+2]?.id]:[n.left,n.right];children.forEach((id,k)=>{if(id)jobs.push({id,depth:j.depth+1,index:heap?2*j.index+1+k:undefined,parent:n.id,side:k?'R':'L'});});}
    // In-order placement keeps every left child physically left of its parent.
    const shown=new Map(levels.flat().map(j=>[j.id,j])), ranks=new Map(), traversal=[];
    let current=jobs[0]?.id, rank=0;
    const child=(id,right)=>{const j=shown.get(id);return !j?0:heap?a[2*j.index+(right?2:1)]?.id:byId.get(id)[right?'right':'left'];};
    while(current||traversal.length){while(current&&shown.has(current)){traversal.push(current);current=child(current,false);}if(!traversal.length)break;const id=traversal.pop();ranks.set(id,rank++);current=child(id,true);}
    const width=Math.max(480,(rank-1)*110+170),height=Math.max(180,levels.length*145);box.style.width=width+'px';box.style.height=height+'px';svg.setAttribute('width',width);svg.setAttribute('height',height);
    levels.forEach((l,depth)=>l.forEach(j=>positions.set(j.id,{x:(ranks.get(j.id)??0)*110+10,y:depth*145+12,j})));
    positions.forEach(({x,y,j})=>{if(j.parent&&positions.has(j.parent)){const p=positions.get(j.parent),line=document.createElementNS(svg.namespaceURI,'line');for(const [k,v] of Object.entries({x1:p.x+75,y1:p.y+110,x2:x+75,y2:y}))line.setAttribute(k,v);svg.append(line);const text=document.createElementNS(svg.namespaceURI,'text');text.setAttribute('x',(p.x+x)/2+82);text.setAttribute('y',(p.y+y)/2+55);text.textContent=j.side;svg.append(text);}const b=node(byId.get(j.id),f,j.index);b.style.left=x+'px';b.style.top=y+'px';box.append(b);});return box;
  }
  function render(){
    const canvas=el('lab-canvas');canvas.replaceChildren();const f=frames[cursor];
    el('lab-prev').disabled=!f||cursor===0;el('lab-next').disabled=!f||cursor===frames.length-1;el('lab-play').disabled=!f||frames.length<2;el('lab-reset').disabled=!f;el('lab-position').textContent=f?`${cursor+1} / ${frames.length}`:'—';
    el('lab-explanation').textContent=f?.text||'Chọn nguồn dữ liệu để bắt đầu.';el('lab-log').replaceChildren(...frames.slice(Math.max(0,cursor-30),cursor+1).map((x,i)=>{const li=create('li','',x.text);li.value=Math.max(0,cursor-30)+i+1;return li;}));
    if(!f)return;
    const a=f.items;el('lab-caption').textContent=`${a.length} phần tử · ${snapshot.demo?'Bộ minh họa C++ độc lập':'Snapshot bộ nhớ C++ lúc '+new Date(snapshot.loadedAt).toLocaleTimeString('vi-VN')} · ${cursor?'Đang phát lại trên bản sao':'Trạng thái ban đầu'}`;
    if(a.length>120)canvas.append(create('p','lab-note','Sơ đồ hiển thị tối đa 120 nút để dễ đọc; thuật toán vẫn xét toàn bộ dữ liệu. Nút ngoài phần hiển thị vẫn được mô tả trong nhật ký.'));
    if(!a.length){const empty=create('div','lab-empty');empty.append(create('h4','','Cấu trúc đang rỗng'),create('p','',f.text));if(!snapshot.demo)empty.append(button('Khám phá bộ minh họa',()=>{el('lab-source').value='1';refresh();}));canvas.append(empty);return;}
    if(kind==='matrix'){const grid=create('div','lab-matrix');grid.append(create('div','lab-axis','[i][j]'));for(let j=0;j<6;j++)grid.append(create('div','lab-axis','j = '+j));for(let i=0;i<3;i++){grid.append(create('div','lab-axis','i = '+i));a.filter(n=>n.row===i).forEach(n=>grid.append(node(n,f,`${n.row}][${n.col}`)));}canvas.append(grid);}
    else if(kind==='bst'||kind==='vip'||kind==='services'){
      canvas.append(tree(a,f,kind!=='bst'));if(kind!=='bst'){canvas.append(create('p','lab-pointer','MẢNG HEAP · con trái = 2i + 1 · con phải = 2i + 2'));const arr=create('div','lab-array');a.slice(0,120).forEach((n,i)=>arr.append(node(n,f,i)));canvas.append(arr);}
    }else if(kind==='stack'){const col=create('div','lab-stack');col.append(create('p','lab-pointer','TOP ↓'));a.slice(0,120).forEach((n,i)=>{col.append(node(n,f,i));col.append(create('span','lab-pointer',i===a.length-1?'nullptr':'↓ next'));});canvas.append(col);}
    else{const chain=create('div','lab-chain');if(kind!=='search')chain.append(create('span','lab-pointer',kind==='queue'?'FRONT →':'HEAD →'));a.slice(0,120).forEach((n,i)=>{const b=node(n,f,i);if(f.lo!==undefined&&(i<f.lo||i>=f.hi)&&!f.found.includes(n.id))b.classList.add('dim');chain.append(b);if(kind!=='search')chain.append(create('span','lab-pointer',i===a.length-1?(kind==='queue'?'← REAR · next = nullptr':'→ nullptr'):'→ next'));});canvas.append(chain);}
  }
  async function refresh(){
    stop();const ticket=++version,source=el('lab-source').value;el('lab-refresh').disabled=true;el('lab-error').hidden=true;el('lab-source-note').textContent='Đang đọc cấu trúc từ C++…';snapshot=null;frames=[];render();
    try{const response=await fetch('/api/structures?demo='+source,{cache:'no-store',signal:AbortSignal.timeout(10000)});const data=await response.json();if(!response.ok||!data.ok)throw new Error(data.message||'Không đọc được cấu trúc.');if(ticket!==version)return;snapshot=data;snapshot.loadedAt=Date.now();loadedSource=source;el('lab-source-note').textContent=data.demo?'Bộ minh họa sinh bằng C++ trong bộ nhớ riêng. Không ghi vào file khách sạn.':'Đọc đúng liên kết và vị trí heap từ C++. Bấm tải lại sau khi thay đổi dữ liệu ở cửa sổ web khác.';controls();build();}
    catch(e){if(ticket!==version)return;el('lab-error').textContent='Không tải được cấu trúc. '+e.message;el('lab-error').hidden=false;el('lab-source-note').textContent='Kiểm tra kết nối với máy chủ rồi chọn “Tải lại cấu trúc”.';}
    finally{if(ticket===version)el('lab-refresh').disabled=false;}
  }
  keys.forEach((k,i)=>{const b=button(names[i],()=>choose(k),'lab-tab');b.id='lab-tab-'+k;b.setAttribute('aria-pressed',String(k===kind));el('lab-tabs').append(b);});
  el('lab-source').addEventListener('change',refresh);el('lab-refresh').addEventListener('click',refresh);
  el('lab-reset').addEventListener('click',()=>{stop();cursor=0;render();});el('lab-prev').addEventListener('click',()=>{stop();cursor=Math.max(0,cursor-1);render();});el('lab-next').addEventListener('click',()=>{stop();cursor=Math.min(frames.length-1,cursor+1);render();});
  el('lab-play').addEventListener('click',()=>{if(timer){stop();return;}if(cursor===frames.length-1)cursor=0;el('lab-play').textContent='Tạm dừng';render();timer=setInterval(()=>{if(cursor<frames.length-1){cursor++;render();}if(cursor===frames.length-1)stop();},Number(el('lab-speed').value));});
  el('lab-speed').addEventListener('change',stop);
  document.addEventListener('hotel-view',e=>{if(e.detail==='structures'){if(!snapshot||loadedSource==='0')refresh();}else stop();});
  document.addEventListener('hotel-data',()=>{if(!el('view-structures').hidden&&el('lab-source').value==='0')refresh();});
  document.addEventListener('visibilitychange',()=>{if(document.hidden)stop();});controls();render();if(!el('view-structures').hidden)refresh();
})();
