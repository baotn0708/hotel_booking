'use strict';

// Giao diện chỉ hiển thị dữ liệu. Mọi nghiệp vụ được thực hiện bởi C++ qua HTTP.
const $ = (id) => document.getElementById(id);
const money = new Intl.NumberFormat('vi-VN', { style: 'currency', currency: 'VND', maximumFractionDigits: 0 });
const number = new Intl.NumberFormat('vi-VN');
const viewTitles = {
  rooms: ['Sơ đồ phòng', 'Một kỳ nghỉ, thật an nhiên.', 'Mọi căn phòng, mọi vị khách — trong tầm tay bạn.'],
  bookings: ['Đặt phòng', 'Mỗi lịch hẹn, một lời chào.', 'Theo dõi các lượt lưu trú và chăm chút từng lần đón khách.'],
  waitlist: ['Danh sách chờ', 'Luôn dành chỗ cho sự chu đáo.', 'Ghi nhận nhu cầu, giữ đúng lượt và ưu tiên đúng khách.'],
  history: ['Lịch sử khách', 'Nhớ những lần khách ghé.', 'Mỗi hành trình đều để lại một câu chuyện.'],
  services: ['Dịch vụ', 'Sự an nhiên từ những điều nhỏ.', 'Tiếp nhận và xử lý các yêu cầu trong suốt kỳ lưu trú.'],
  structures: ['Cấu trúc dữ liệu', 'Một hệ thống, nhiều bài học.', 'Khám phá các cấu trúc dữ liệu đứng sau từng thao tác.']
};
const serviceNames = { cleaning: 'Dọn phòng', food: 'Đồ ăn', other: 'Yêu cầu khác' };
let state = null;
let currentView = 'rooms';
let roomDisplay = 'floor';
let historyPhone = '';
let requestNumber = 0;
let pendingMutation = false;
let toastTimer;
let selectedRoom = null;

function element(tag, className, text) {
  const node = document.createElement(tag);
  if (className) node.className = className;
  if (text !== undefined) node.textContent = String(text);
  return node;
}
function icon(name) {
  const svg = document.createElementNS('http://www.w3.org/2000/svg', 'svg');
  const use = document.createElementNS('http://www.w3.org/2000/svg', 'use');
  use.setAttribute('href', '#icon-' + name);
  svg.setAttribute('aria-hidden', 'true');
  svg.append(use);
  return svg;
}
function actionButton(text, className, handler) {
  const button = element('button', className, text);
  button.type = 'button';
  button.addEventListener('click', handler);
  return button;
}
function localISO(date) {
  return `${date.getFullYear()}-${String(date.getMonth() + 1).padStart(2, '0')}-${String(date.getDate()).padStart(2, '0')}`;
}
function displayDate(date) {
  if (!date) return '—';
  const parts = date.split('-');
  return parts.length === 3 ? `${parts[2]}/${parts[1]}/${parts[0]}` : date;
}
function nights(start, end) {
  return Math.round((Date.parse(end + 'T00:00:00Z') - Date.parse(start + 'T00:00:00Z')) / 86400000);
}
function setConnection(connected, loading = false) {
  const node = $('connection');
  node.className = 'connection' + (loading ? ' connecting' : connected ? '' : ' offline');
  node.querySelector('span').textContent = loading ? 'Đang kết nối' : connected ? 'Đã kết nối C++' : 'Mất kết nối';
}
function toast(message, error = false) {
  clearTimeout(toastTimer);
  $('toast').textContent = message;
  $('toast').className = 'toast' + (error ? ' error' : '');
  $('toast').hidden = false;
  toastTimer = setTimeout(() => { $('toast').hidden = true; }, error ? 7000 : 4500);
}
function showError(message) {
  const box = $('global-error');
  box.replaceChildren(element('span', '', message + ' '));
  box.append(actionButton('Thử tải lại', 'text-button', () => loadState()));
  box.hidden = false;
}
function formError(id, message) {
  $(id).textContent = message;
  $(id).hidden = !message;
}
function currentQuery() {
  const min = $('min-price').value || '0';
  const max = $('max-price').value || '1000000000';
  if (!/^[0-9]+$/.test(min) || !/^[0-9]+$/.test(max) || Number(min) > Number(max)) {
    throw new Error('Giá thấp nhất phải nhỏ hơn hoặc bằng giá cao nhất.');
  }
  const checkIn = $('check-in').value;
  const checkOut = $('check-out').value;
  if (!checkIn || !checkOut || checkIn >= checkOut) throw new Error('Ngày trả phòng phải sau ngày nhận phòng.');
  return new URLSearchParams({ checkIn, checkOut, type: $('room-type').value, minPrice: min, maxPrice: max, sort: $('price-sort').value });
}
async function api(path, options = {}) {
  const controller = new AbortController();
  const timeout = setTimeout(() => controller.abort(), 15000);
  try {
    const response = await fetch(path, { ...options, signal: controller.signal, cache: 'no-store' });
    let data;
    try { data = await response.json(); }
    catch { throw new Error('Phản hồi máy chủ không hợp lệ. Hãy kiểm tra chương trình web_server.'); }
    setConnection(true);
    if (!response.ok || !data.ok) throw new Error(data.message || 'Không thể thực hiện yêu cầu.');
    return data;
  } catch (error) {
    if (error.name === 'AbortError' || error instanceof TypeError) {
      setConnection(false);
      throw new Error('Không kết nối được máy chủ C++. Kiểm tra web_server đang chạy và thử lại.');
    }
    throw error;
  } finally { clearTimeout(timeout); }
}
async function loadState() {
  const request = ++requestNumber;
  try {
    const params = currentQuery();
    $('search-form').setAttribute('aria-busy', 'true');
    const next = await api('/api/state?' + params.toString());
    if (request !== requestNumber) return;
    state = next;
    $('global-error').hidden = true;
    renderAll();
  } catch (error) {
    if (request !== requestNumber) return;
    showError(error.message);
    if (!state) $('floor-map').replaceChildren(emptyState('Chưa tải được dữ liệu', 'Khởi chạy web_server rồi chọn “Thử tải lại”.'));
  } finally {
    if (request === requestNumber) $('search-form').removeAttribute('aria-busy');
  }
}
async function mutate(path, data = {}, { form = null, errorId = null, dialogId = null } = {}) {
  if (pendingMutation) {
    toast('Đang xử lý thao tác trước. Vui lòng đợi một chút.');
    return;
  }
  pendingMutation = true;
  const submit = form && form.querySelector('[type="submit"]');
  if (submit) submit.disabled = true;
  if (form) form.setAttribute('aria-busy', 'true');
  if (errorId) formError(errorId, '');
  try {
    const result = await api(path, { method: 'POST', body: data instanceof URLSearchParams ? data : new URLSearchParams(data) });
    if (dialogId) $(dialogId).close();
    if (form) form.reset();
    toast(result.message || 'Thao tác thành công.');
    await loadState();
  } catch (error) {
    if (errorId) formError(errorId, error.message);
    else toast(error.message, true);
  } finally {
    pendingMutation = false;
    if (submit) submit.disabled = false;
    if (form) form.removeAttribute('aria-busy');
  }
}
function switchView(name, updateHash = true) {
  if (!viewTitles[name]) name = 'rooms';
  currentView = name;
  document.querySelectorAll('.view').forEach((view) => { view.hidden = view.id !== 'view-' + name; });
  document.querySelectorAll('.nav-item').forEach((button) => {
    const active = button.dataset.view === name;
    button.classList.toggle('active', active);
    if (active) button.setAttribute('aria-current', 'page');
    else button.removeAttribute('aria-current');
  });
  $('breadcrumb-current').textContent = viewTitles[name][0];
  $('page-title').textContent = viewTitles[name][1];
  $('page-description').textContent = viewTitles[name][2];
  const label = name === 'waitlist' ? 'Thêm khách chờ' : name === 'services' ? 'Yêu cầu dịch vụ' : 'Đặt phòng mới';
  $('primary-action').replaceChildren(element('span', 'plus', '+'), document.createTextNode(' ' + label));
  $('primary-action').hidden = name === 'structures';
  document.dispatchEvent(new CustomEvent('hotel-view', { detail: name }));
  if (updateHash && location.hash !== '#' + name) history.replaceState(null, '', '#' + name);
}
function confirmAction(title, description, confirmLabel) {
  const dialog = $('confirmation-dialog');
  if (dialog.open) return Promise.resolve(false);
  $('confirmation-title').textContent = title;
  $('confirmation-description').textContent = description;
  $('confirmation-submit').textContent = confirmLabel;
  dialog.returnValue = 'cancel';
  return new Promise((resolve) => {
    dialog.addEventListener('close', () => resolve(dialog.returnValue === 'confirm'), { once: true });
    dialog.showModal();
  });
}
function emptyState(title, description, buttonText, handler) {
  const box = element('div', 'empty-state');
  box.append(element('span', 'empty-symbol', '✳'), element('h3', '', title), element('p', '', description));
  if (buttonText && handler) box.append(actionButton(buttonText, 'button secondary', handler));
  return box;
}
function renderAll() {
  if (!state) return;
  const stats = state.stats;
  $('stat-total').textContent = stats.totalRooms;
  $('stat-available').textContent = stats.availableRooms;
  $('stat-bookings').textContent = stats.activeBookings;
  $('stat-waiting').textContent = stats.waiting;
  $('booking-count').textContent = stats.activeBookings;
  $('wait-count').textContent = stats.waiting;
  $('service-count').textContent = stats.pendingServices;
  $('undo-button').disabled = !state.undoBookingId;
  $('undo-hint').textContent = state.undoBookingId ? `Có thể khôi phục đơn #${state.undoBookingId}. Nếu lịch phòng đã bị trùng, hệ thống sẽ giữ thao tác để thử lại sau.` : 'Chưa có thao tác hủy để hoàn tác.';
  $('process-wait').disabled = !state.waitlist.length;
  $('process-service').disabled = !state.services.length;
  document.dispatchEvent(new Event('hotel-data'));
  renderRooms();
  renderBookings();
  renderWaitlist();
  renderHistory();
  renderServices();
  const oldRoom = $('service-room').value;
  $('service-room').replaceChildren(...state.rooms.map((room) => {
    const option = element('option', '', `Phòng ${room.id} · ${room.typeName}`);
    option.value = room.id;
    return option;
  }));
  if (state.rooms.some((room) => String(room.id) === oldRoom)) $('service-room').value = oldRoom;
}
function renderRooms() {
  const query = state.query;
  const count = state.roomOrder.length;
  $('room-subtitle').textContent = `${count} phòng trống phù hợp · ${displayDate(query.checkIn)} — ${displayDate(query.checkOut)}`;
  $('nights-label').textContent = `${nights(query.checkIn, query.checkOut)} đêm lưu trú`;
  const floors = [...new Set(state.rooms.map((room) => room.floor))].sort((a, b) => a - b);
  const rows = floors.map((floor) => {
    const row = element('div', 'floor-row');
    const label = element('div', 'floor-label');
    label.append(document.createTextNode('TẦNG'), element('strong', '', String(floor).padStart(2, '0')));
    const rooms = element('div', 'floor-rooms');
    state.rooms.filter((room) => room.floor === floor).sort((a, b) => a.id - b.id).forEach((room) => {
      const excluded = !room.matches;
      const button = element('button', 'room-card' + (!room.available ? ' occupied' : '') + (excluded ? ' excluded' : ''));
      button.type = 'button';
      button.disabled = !room.available || excluded;
      button.setAttribute('aria-label', `Phòng ${room.id}, ${room.typeName}, ${money.format(room.price)} một đêm, ${excluded ? 'ngoài bộ lọc' : room.available ? 'còn trống, chọn để đặt phòng' : 'đã có lịch đặt'}`);
      const top = element('div', 'room-top');
      top.append(element('span', 'room-number', room.id), icon('bed'));
      const price = element('div', 'room-price');
      price.append(document.createTextNode(number.format(room.price) + ' ₫'), element('small', '', '/ đêm'));
      button.append(top, element('span', 'room-type', room.typeName), price);
      if (!room.available) button.append(element('span', 'room-state', 'Đã có lịch đặt'));
      button.addEventListener('click', () => openBooking(room));
      rooms.append(button);
    });
    row.append(label, rooms);
    return row;
  });
  $('floor-map').replaceChildren(...rows);
  if (!count) {
    $('room-results').replaceChildren(emptyState('Chưa có phòng trống phù hợp', 'Thử đổi khoảng ngày hoặc ngân sách. Nếu các phòng đều đã được đặt, bạn có thể thêm khách vào danh sách chờ.', 'Thêm khách chờ', openWait));
  } else {
    const available = state.roomOrder.map((id) => state.rooms.find((room) => room.id === id)).filter(Boolean);
    const table = makeTable(['Phòng', 'Loại phòng', 'Tầng', 'Giá / đêm', ''], available.map((room) => {
      const button = actionButton('Đặt phòng →', 'small-button', () => openBooking(room));
      return [element('strong', '', room.id), room.typeName, 'Tầng ' + room.floor, money.format(room.price), button];
    }));
    $('room-results').replaceChildren(table);
  }
  updateRoomDisplay();
}
function updateRoomDisplay() {
  $('floor-map').hidden = roomDisplay !== 'floor';
  $('room-results').hidden = roomDisplay !== 'list';
  $('floor-view-btn').classList.toggle('selected', roomDisplay === 'floor');
  $('list-view-btn').classList.toggle('selected', roomDisplay === 'list');
  $('floor-view-btn').setAttribute('aria-pressed', String(roomDisplay === 'floor'));
  $('list-view-btn').setAttribute('aria-pressed', String(roomDisplay === 'list'));
  $('room-title').textContent = roomDisplay === 'floor' ? 'Sơ đồ phòng' : 'Phòng trống theo giá';
}
function makeTable(headings, rows) {
  const table = element('table');
  const head = element('thead');
  const header = element('tr');
  headings.forEach((label) => { const th = element('th', '', label); th.scope = 'col'; header.append(th); });
  head.append(header);
  const body = element('tbody');
  rows.forEach((values) => {
    const row = element('tr');
    values.forEach((value) => {
      const cell = element('td');
      if (value instanceof Node) cell.append(value);
      else cell.textContent = String(value);
      row.append(cell);
    });
    body.append(row);
  });
  table.append(head, body);
  return table;
}
function bookingTable(bookings) {
  return makeTable(['Mã đơn / Phòng', 'Khách lưu trú', 'Khoảng ngày', 'Tiền phòng', 'Trạng thái', ''], bookings.map((booking) => {
    const identity = element('div');
    identity.append(element('strong', '', '#' + booking.id), element('small', '', 'Phòng ' + booking.roomId));
    const guest = element('div');
    guest.append(element('strong', '', booking.guest), element('small', '', booking.phone));
    const dates = element('div');
    dates.append(document.createTextNode(displayDate(booking.checkIn) + ' → ' + displayDate(booking.checkOut)), element('small', '', nights(booking.checkIn, booking.checkOut) + ' đêm'));
    const badge = element('span', 'badge' + (booking.active ? '' : ' cancelled'), booking.active ? 'Đang hiệu lực' : 'Đã hủy');
    const action = booking.active ? actionButton('Hủy đơn', 'small-button danger', async () => {
      if (await confirmAction('Hủy đơn đặt phòng?', `Đơn #${booking.id} của ${booking.guest}, phòng ${booking.roomId} sẽ được hủy. Bạn có thể hoàn tác nếu phòng còn trống.`, 'Hủy đơn')) mutate('/api/cancel', { bookingId: booking.id });
    }) : element('span', '', '—');
    return [identity, guest, dates, money.format(booking.total), badge, action];
  }));
}
function renderBookings() {
  const bookings = [...state.bookings].sort((a, b) => b.id - a.id);
  $('bookings-content').replaceChildren(bookings.length ? bookingTable(bookings) : emptyState('Sẵn sàng đón vị khách đầu tiên', 'Các đơn đặt phòng mới sẽ xuất hiện tại đây. Bắt đầu bằng việc chọn một căn phòng còn trống.', 'Tìm phòng trống', () => switchView('rooms')));
}
function renderWaitlist() {
  if (!state.waitlist.length) {
    $('waitlist-content').replaceChildren(element('div', 'panel'));
    $('waitlist-content').firstChild.append(emptyState('Chưa có khách trong danh sách chờ', 'Khi hết phòng phù hợp, ghi nhận nhu cầu của khách để có thể phân bổ khi phòng trống trở lại.', 'Thêm khách chờ', openWait));
    return;
  }
  $('waitlist-content').replaceChildren(...state.waitlist.map((wait, index) => {
    const card = element('article', 'queue-card');
    const info = element('div', 'queue-info');
    const header = element('div', 'queue-header');
    header.append(element('h3', '', wait.guest), element('span', 'badge' + (wait.priority > 0 ? ' vip' : ' normal'), wait.priority > 0 ? `VIP · mức ${wait.priority}` : 'Khách thường'));
    const details = element('div', 'queue-details');
    details.append(element('span', '', wait.phone), element('span', '', `${displayDate(wait.checkIn)} → ${displayDate(wait.checkOut)}`), element('span', '', wait.type === 0 ? 'Bất kỳ loại phòng' : wait.typeName), element('span', '', `Tối đa ${money.format(wait.maxPrice)} / đêm`), element('span', '', `Mã chờ #${wait.id}`));
    info.append(header, details);
    card.append(element('div', 'queue-position', String(index + 1).padStart(2, '0')), info, actionButton('Rời hàng chờ', 'small-button danger', async () => {
      if (await confirmAction('Xóa lượt chờ?', `Lượt chờ #${wait.id} của ${wait.guest} sẽ được xóa khỏi danh sách. Thao tác này không thể hoàn tác.`, 'Xóa lượt chờ')) mutate('/api/wait/remove', { id: wait.id });
    }));
    return card;
  }));
}
function renderHistory() {
  if (!historyPhone) {
    $('history-content').replaceChildren(emptyState('Mỗi vị khách, một lịch sử riêng', 'Nhập đúng số điện thoại đã dùng khi đặt phòng để xem những lượt lưu trú và đơn đã hủy.'));
    return;
  }
  const bookings = state.bookings.filter((booking) => booking.phone === historyPhone).sort((a, b) => b.id - a.id);
  if (!bookings.length) {
    $('history-content').replaceChildren(emptyState('Chưa tìm thấy lượt đặt phòng', `Không có lịch sử với số điện thoại ${historyPhone}. Kiểm tra lại số đã nhập.`));
    return;
  }
  const summary = element('div', 'history-summary', `${historyPhone} · ${bookings.length} lượt đặt phòng · ${bookings.filter((booking) => booking.active).length} đơn đang hiệu lực`);
  $('history-content').replaceChildren(summary, bookingTable(bookings));
}
function renderServices() {
  if (!state.services.length) {
    $('services-content').replaceChildren(element('div', 'panel'));
    $('services-content').firstChild.append(emptyState('Mọi yêu cầu đã được chăm sóc', 'Các yêu cầu dịch vụ mới sẽ được sắp xếp theo độ khẩn, sau đó theo thứ tự tiếp nhận.', 'Tạo yêu cầu dịch vụ', openService));
    return;
  }
  $('services-content').replaceChildren(...state.services.map((service, index) => {
    const card = element('article', 'queue-card');
    const info = element('div', 'queue-info');
    const header = element('div', 'queue-header');
    header.append(element('h3', '', `Phòng ${service.roomId} · ${serviceNames[service.kind] || service.kind}`), element('span', 'badge' + (service.urgency >= 4 ? ' urgent' : ' normal'), `Độ khẩn ${service.urgency}/5`));
    const details = element('div', 'queue-details');
    details.append(element('span', '', `Yêu cầu #${service.id}`), element('span', '', index === 0 ? 'Tiếp theo cần xử lý' : `Thứ tự xử lý: ${index + 1}`));
    info.append(header, details);
    if (service.note) info.append(element('p', 'queue-note', service.note));
    card.append(element('div', 'queue-position', String(index + 1).padStart(2, '0')), info);
    if (index === 0) card.append(actionButton('Hoàn tất ✓', 'small-button', () => mutate('/api/service/process')));
    return card;
  }));
}
function openBooking(room) {
  if (!state) return toast('Chưa tải được dữ liệu phòng.', true);
  selectedRoom = room;
  $('booking-form').reset();
  $('booking-room').value = room.id;
  $('booking-room-label').textContent = room.id;
  $('booking-summary').textContent = `${room.typeName} · Tầng ${room.floor} · ${money.format(room.price)} / đêm`;
  $('booking-in').value = state.query.checkIn;
  $('booking-out').value = state.query.checkOut;
  formError('booking-error', '');
  updateEstimate();
  $('booking-dialog').showModal();
}
function updateEstimate() {
  if (!selectedRoom) return;
  const stay = nights($('booking-in').value, $('booking-out').value);
  const valid = Number.isFinite(stay) && stay > 0;
  $('booking-nights').textContent = valid ? `Tổng tiền phòng · ${stay} đêm` : 'Vui lòng chọn khoảng ngày hợp lệ';
  $('booking-total').textContent = valid ? money.format(stay * selectedRoom.price) : '—';
}
function openWait() {
  $('wait-form').reset();
  $('wait-in').value = state ? state.query.checkIn : $('check-in').value;
  $('wait-out').value = state ? state.query.checkOut : $('check-out').value;
  $('wait-type').value = state ? String(state.query.type) : $('room-type').value;
  $('wait-price').value = state ? String(state.query.maxPrice) : ($('max-price').value || '1000000000');
  formError('wait-error', '');
  $('wait-dialog').showModal();
}
function openService() {
  if (!state) return toast('Chưa tải được danh sách phòng.', true);
  $('service-form').reset();
  formError('service-error', '');
  $('service-dialog').showModal();
}
function byteLength(text) { return new TextEncoder().encode(text).length; }
function validateForm(form, errorId) {
  const fields = new FormData(form);
  for (const [name, label, max] of [['guest', 'Họ tên', 80], ['phone', 'Số điện thoại', 20], ['note', 'Ghi chú', 160]]) {
    if (fields.has(name) && byteLength(String(fields.get(name)).trim()) > max) {
      formError(errorId, `${label} quá dài (tối đa ${max} byte UTF-8). Vui lòng viết ngắn hơn.`);
      return null;
    }
  }
  if (fields.has('guest') && !String(fields.get('guest')).trim()) { formError(errorId, 'Vui lòng nhập họ tên khách.'); return null; }
  if (fields.has('phone') && !/^[+0-9 -]{3,20}$/.test(String(fields.get('phone')).trim())) { formError(errorId, 'Số điện thoại gồm 3–20 ký tự, chỉ gồm số, dấu +, dấu - và khoảng trắng.'); return null; }
  if (fields.has('checkIn') && String(fields.get('checkIn')) >= String(fields.get('checkOut'))) { formError(errorId, 'Ngày trả phòng phải sau ngày nhận phòng.'); return null; }
  const values = new URLSearchParams();
  for (const [key, value] of fields) values.set(key, String(value).trim());
  return values;
}

// Điều khiển và nạp dữ liệu lần đầu.
const today = new Date();
const tomorrow = new Date(today);
tomorrow.setDate(tomorrow.getDate() + 1);
$('check-in').value = localISO(today);
$('check-out').value = localISO(tomorrow);
$('today-label').textContent = new Intl.DateTimeFormat('vi-VN', { weekday: 'long', day: '2-digit', month: 'long', year: 'numeric' }).format(today);
document.querySelectorAll('.nav-item').forEach((button) => button.addEventListener('click', () => switchView(button.dataset.view)));
window.addEventListener('hashchange', () => switchView(location.hash.slice(1), false));
$('search-form').addEventListener('submit', (event) => { event.preventDefault(); loadState(); });
$('price-sort').addEventListener('change', () => { roomDisplay = 'list'; loadState(); });
$('floor-view-btn').addEventListener('click', () => { roomDisplay = 'floor'; updateRoomDisplay(); });
$('list-view-btn').addEventListener('click', () => { roomDisplay = 'list'; updateRoomDisplay(); });
$('check-in').addEventListener('change', () => {
  if ($('check-in').value && $('check-out').value <= $('check-in').value) {
    const next = new Date($('check-in').value + 'T12:00:00');
    next.setDate(next.getDate() + 1);
    $('check-out').value = localISO(next);
  }
});
$('primary-action').addEventListener('click', () => {
  if (currentView === 'waitlist') return openWait();
  if (currentView === 'services') return openService();
  switchView('rooms');
  if (state && state.roomOrder.length) {
    const room = state.rooms.find((entry) => entry.id === state.roomOrder[0]);
    if (room) return openBooking(room);
  }
  toast('Chọn khoảng ngày và tìm phòng trống trước khi đặt.');
  $('check-in').focus();
});
$('open-wait-from-rooms').addEventListener('click', openWait);
$('booking-in').addEventListener('change', updateEstimate);
$('booking-out').addEventListener('change', updateEstimate);
$('undo-button').addEventListener('click', () => mutate('/api/undo'));
$('process-wait').addEventListener('click', () => mutate('/api/wait/process'));
$('process-service').addEventListener('click', () => mutate('/api/service/process'));
$('history-form').addEventListener('submit', (event) => {
  event.preventDefault();
  historyPhone = $('history-phone').value.trim();
  if (state) renderHistory();
  else toast('Chưa kết nối được máy chủ.', true);
});
for (const [formId, path, errorId, dialogId] of [
  ['booking-form', '/api/book', 'booking-error', 'booking-dialog'],
  ['wait-form', '/api/wait', 'wait-error', 'wait-dialog'],
  ['service-form', '/api/service', 'service-error', 'service-dialog']
]) {
  $(formId).addEventListener('submit', (event) => {
    event.preventDefault();
    const data = validateForm(event.currentTarget, errorId);
    if (data) mutate(path, data, { form: event.currentTarget, errorId, dialogId });
  });
}
document.querySelectorAll('[data-close]').forEach((button) => button.addEventListener('click', () => $(button.dataset.close).close()));
document.querySelectorAll('dialog').forEach((dialog) => dialog.addEventListener('click', (event) => {
  if (event.target !== dialog) return;
  const rect = dialog.getBoundingClientRect();
  if (event.clientX < rect.left || event.clientX > rect.right || event.clientY < rect.top || event.clientY > rect.bottom) dialog.close();
}));
switchView(location.hash.slice(1) || 'rooms', false);
loadState();
