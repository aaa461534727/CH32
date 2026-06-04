var i18n = {
    zh: {
        // Login
        login_title: '登录', user_label: '用户', pass_label: '密码', login_btn: '登录',
        logging_in: '登录中...', login_success: '登录成功!', login_failed: '登录失败', error: '错误',
        credentials: '登录凭据', username: '用户名', password: '密码', update_btn: '更新凭据',

        // Menu
        menu_status: '系统状态', menu_network: '网络设置', menu_vpn: 'VPN设置', menu_serial: '串口设置',
        menu_system: '系统管理', menu_cron: '定时任务', menu_terminal: 'Web终端', menu_gps: 'GPS配置', menu_logout: '退出登录',

        // Dashboard (Status)
        title_dashboard: 'DTU 仪表板',
        device_info: '设备信息', model: '型号', sn: '序列号', version: '硬件版本',
        fw_info: '固件信息', fw_version: '固件版本', os_name: '操作系统', git_version: 'Git版本',
        network: '网络', mac: 'MAC地址', ip: 'IP地址', link: '连接状态', speed: '连接速率', duplex: '双工模式',
        wired_eth: '有线以太网', lte4g: '蜂窝网络', lte_module: 'LTE模块',
        lte_sn: '模块SN', lte_dev: 'AT设备', lte_operator: '运营商', lte_signal: '信号强度', lte_network_type: '网络制式',
        sim_status: 'SIM状态', iccid: 'ICCID', imei: 'IMEI', attach_status: '驻网状态',
        reg_ok: '已注册', reg_failed: '注册失败', reg_unknown: '未知状态',
        ready: '就绪', pin_required: '需PIN码', puk_required: '需PUK码', not_inserted: '未插卡',
        device_not_found: '未找到设备',
        unavailable: '不可用',
        connected: '已连接', disconnected: '未连接', full: '全双工', half: '半双工',
        serial: '串口', baud: '波特率',
        gps: 'GPS', latitude: '纬度', longitude: '经度', satellites: '卫星数',
        adc: 'ADC', temperature: '温度', vref: '参考电压',
        system: '系统', rtc_time: 'RTC时间', mcu: '芯片型号', heap_usage: '内存使用',

        // Network Page
        title_network: '网络设置', net_config: '网络配置',
        wired_eth_config: '有线以太网设置',
        cellular_config: '蜂窝网络设置',
        dhcp: '自动获取IP(DHCP)', static_ip_hint: '关闭DHCP设置静态IP',
        ip_address: 'IP地址', subnet_mask: '子网掩码', gateway: '网关',
        dns1: 'DNS服务器 1', dns2: 'DNS服务器 2', save_network: '保存网络',
        net_priority: '网络优先', net_priority_eth: '以太网优先',
        net_priority_lte: '4G蜂窝优先',
        net_priority_no_lte: '未检测到4G蜂窝网络，当前仅支持以太网优先',
        modem_no_device_hint: '未检测到蜂窝网络设备，已隐藏蜂窝网络设置。',
        modem_auto_dial: '蜂窝自动拨号',
        modem_sim_slot: 'SIM卡来源',
        modem_sim_internal: '内置SIM卡',
        modem_sim_external: '外置SIM卡',
        modem_apn: 'APN接入点',
        modem_sim_pin: 'SIM卡PIN密码',
        modem_dial_mode: '拨号模式',
        modem_work_mode: '拨号工作模式',
        modem_work_mode_router: '路由模式',
        modem_work_mode_nic: '网卡模式',
        dhcps_config: 'DHCP服务器设置',
        dhcps_enable: '启用DHCP服务器',
        dhcps_start: '地址池起始IP',
        dhcps_end: '地址池结束IP',
        dhcps_lease_min: '租约时间(分钟)',
        dhcps_use_local_gw: '使用本机IP作为网关',
        dhcps_gateway: 'DHCP网关',
        dhcps_dns: 'DHCP DNS',
        dhcps_not_supported: '当前固件未启用DHCP服务器功能',

        // MQTT Page
        menu_mqtt: 'MQTT设置', mqtt_config: 'MQTT配置',
        mqtt_enable: '启用 MQTT', mqtt_broker: '服务器地址',
        mqtt_port: '端口', mqtt_client_id: '客户端ID',
        mqtt_user: '用户名', mqtt_pass: '密码',
        mqtt_topic: '发布Topic', mqtt_interval: '上报间隔(秒)',
        mqtt_proto: 'MQTT 协议', mqtt_keepalive: '保活时间(秒)', mqtt_reconnect: '重连间隔(秒)',
        mqtt_clean: '清除会话', mqtt_will_enable: '开启遗言', mqtt_will_topic: '遗言 Topic', mqtt_will_msg: '遗言消息',
        mqtt_will_qos: '遗言 QoS', mqtt_will_retain: '遗言保留', mqtt_ssl: 'SSL 加密',
        mqtt_auth: '连接验证', mqtt_offline_cache: '断网缓存', mqtt_tls_verify_mode: '认证方式',
        mqtt_tls_no_verify: '不认证证书', mqtt_tls_verify_cert: '认证证书',
        enabled: '开启', disabled: '关闭',

        // VPN Page
        title_vpn: 'VPN设置', vpn_config: 'VPN配置 (WireGuard)',
        vpn_enable: '启用 VPN', vpn_ip: '本机 VPN IP', vpn_priv_key: '本机私钥',
        vpn_peer_pub: '对端公钥', vpn_endpoint: '对端地址', vpn_port: '对端端口',
        vpn_preshared_key: '预共享密钥 (可选)', vpn_keepalive: '保活间隔(秒)', vpn_allowed: '允许 IP',

        // Serial Page
        title_config: '串口设置', uart_config: 'UART配置',
        uart_port: '串口端口', baud_rate: '波特率', data_bits: '数据位',
        parity: '校验位', stop_bits: '停止位', flow_control: '流控',
        action: '操作', save_config: '保存配置',

        // System Page
        title_system: '系统管理',
        product_info: '产品信息', serial_number: '序列号', hw_version: '硬件版本',
        // Hostname
        hostname: '主机名', save_hostname: '保存主机名',
        // Time
        time_settings: '时间设置', ntp_server: 'NTP服务器', ntp_status: 'NTP状态',
        save_btn: '保存', sync_btn: 'NTP同步', opt_sync_browser: '同步浏览器时间',
        // Actions
        system_actions: '系统操作', reboot_btn: '重启系统', reset_btn: '恢复出厂设置',
        confirm_reboot: '确定要重启系统吗？', confirm_reset: '确定要恢复出厂设置吗？', rebooting: '重启中...',

        // Cron Page
        cron_title: '定时任务', cron_add: '添加任务', cron_type: '类型', cron_time: '时间',
        cron_action: '动作', cron_op: '操作',
        cron_once: '一次性', cron_daily: '每天', cron_weekly: '每周', cron_monthly: '每月',
        cron_hourly: '每小时', cron_minutely: '每分钟',
        cron_reboot: '重启系统', cron_net: '重启网络', cron_ntp: 'NTP同步',
        cron_del: '删除', cron_save: '保存', cron_enabled: '启用', cron_empty: '无任务',
        wday: '星期', mday: '日期',

        // GPS Page
        title_gps: 'GPS 设置', gps_config: 'GPS 配置', gps_enable: '启用 GPS',
        baud_rate: '波特率', gps_status: 'GPS 状态', altitude: '海拔', utc_time: 'UTC时间',

        // Modal & Messages
        save_success: '配置保存成功', reboot_now: '重新启动', continue_config: '继续配置',
        save: '保存配置', optional: '选填'
    },
    en: {
        // Login
        login_title: 'Login', user_label: 'User', pass_label: 'Password', login_btn: 'Login',
        logging_in: 'Logging...', login_success: 'Success!', login_failed: 'Failed', error: 'Error',
        credentials: 'Login', username: 'User', password: 'Pass', update_btn: 'Update',

        // Menu
        menu_status: 'Status', menu_network: 'Network', menu_vpn: 'VPN', menu_serial: 'Serial',
        menu_system: 'System', menu_cron: 'Tasks', menu_terminal: 'Terminal', menu_gps: 'GPS', menu_logout: 'Logout',

        // Dashboard (Status)
        title_dashboard: 'Dashboard',
        device_info: 'Device', model: 'Model', sn: 'SN', version: 'HW Ver',
        fw_info: 'Firmware Info', fw_version: 'FW Ver', os_name: 'OS', git_version: 'Git Ver',
        network: 'Network', mac: 'MAC', ip: 'IP', link: 'Link', speed: 'Speed', duplex: 'Duplex',
        wired_eth: 'Wired Ethernet', lte4g: '4G LTE', lte_module: 'LTE Module',
        lte_sn: 'Module SN', lte_dev: 'AT Device', lte_operator: 'Operator', lte_signal: 'Signal', lte_network_type: 'Network Type',
        sim_status: 'SIM Status', iccid: 'ICCID', imei: 'IMEI', attach_status: 'Registration Status',
        reg_ok: 'Registered', reg_failed: 'Registration Failed', reg_unknown: 'Unknown',
        ready: 'Ready', pin_required: 'PIN Required', puk_required: 'PUK Required', not_inserted: 'Not Inserted',
        device_not_found: 'Device Not Found',
        unavailable: 'Unavailable',
        connected: 'Connected', disconnected: 'Disconnected', full: 'Full Duplex', half: 'Half Duplex',
        serial: 'Serial', baud: 'Baud',
        gps: 'GPS', latitude: 'Lat', longitude: 'Lon', satellites: 'Sats',
        adc: 'ADC', temperature: 'Temp', vref: 'Vref',
        system: 'System', rtc_time: 'RTC', mcu: 'MCU', heap_usage: 'Heap',

        // GPS Page
        title_gps: 'GPS Settings', gps_config: 'GPS Config', gps_enable: 'Enable GPS',
        baud_rate: 'Baud Rate', gps_status: 'GPS Status', altitude: 'Altitude', utc_time: 'UTC Time',

        // Network Page
        title_network: 'Network', net_config: 'Network',
        wired_eth_config: 'Wired Ethernet Settings',
        cellular_config: 'Cellular Network Settings',
        dhcp: 'Auto IP (DHCP)', static_ip_hint: 'Disable DHCP for static IP',
        ip_address: 'IP', subnet_mask: 'Mask', gateway: 'Gateway',
        dns1: 'DNS Server 1', dns2: 'DNS Server 2', save_network: 'Save',
        net_priority: 'Network Priority', net_priority_eth: 'Ethernet First',
        net_priority_lte: 'Cellular 4G First',
        net_priority_no_lte: '4G cellular is unavailable, Ethernet priority only',
        modem_no_device_hint: 'No cellular modem detected, cellular settings are hidden.',
        modem_auto_dial: 'Cellular Auto Dial',
        modem_sim_slot: 'SIM Source',
        modem_sim_internal: 'Built-in SIM',
        modem_sim_external: 'External SIM',
        modem_apn: 'APN',
        modem_sim_pin: 'SIM PIN',
        modem_dial_mode: 'Dial Mode',
        modem_work_mode: 'Dial Work Mode',
        modem_work_mode_router: 'Router Mode',
        modem_work_mode_nic: 'NIC Mode',
        dhcps_config: 'DHCP Server Settings',
        dhcps_enable: 'Enable DHCP Server',
        dhcps_start: 'Pool Start IP',
        dhcps_end: 'Pool End IP',
        dhcps_lease_min: 'Lease Time (minutes)',
        dhcps_use_local_gw: 'Use Local IP as Gateway',
        dhcps_gateway: 'DHCP Gateway',
        dhcps_dns: 'DHCP DNS',
        dhcps_not_supported: 'DHCP server is not enabled in current firmware',

        // MQTT Page
        menu_mqtt: 'MQTT', mqtt_config: 'MQTT Config',
        mqtt_enable: 'Enable MQTT', mqtt_broker: 'Broker Host',
        mqtt_port: 'Port', mqtt_client_id: 'Client ID',
        mqtt_user: 'Username', mqtt_pass: 'Password',
        mqtt_topic: 'Topic', mqtt_interval: 'Interval (s)',
        mqtt_proto: 'Protocol', mqtt_keepalive: 'Keepalive (s)', mqtt_reconnect: 'Reconnect (s)',
        mqtt_clean: 'Clean Session', mqtt_will_enable: 'Enable Will', mqtt_will_topic: 'Will Topic', mqtt_will_msg: 'Will Msg',
        mqtt_will_qos: 'Will QoS', mqtt_will_retain: 'Will Retain', mqtt_ssl: 'SSL',
        mqtt_auth: 'Authentication', mqtt_offline_cache: 'Offline Cache', mqtt_tls_verify_mode: 'Verify Mode',
        mqtt_tls_no_verify: 'Do Not Verify Cert', mqtt_tls_verify_cert: 'Verify Certificate',
        enabled: 'Enable', disabled: 'Disable',

        // VPN Page
        title_vpn: 'VPN Settings', vpn_config: 'VPN Configuration (WireGuard)',
        vpn_enable: 'Enable VPN', vpn_ip: 'Local VPN IP', vpn_priv_key: 'Private Key',
        vpn_peer_pub: 'Peer Public Key', vpn_endpoint: 'Endpoint IP', vpn_port: 'Endpoint Port',
        vpn_preshared_key: 'Preshared Key (Optional)', vpn_keepalive: 'Keepalive (s)', vpn_allowed: 'Allowed IPs',

        // Serial Page
        title_config: 'Serial', uart_config: 'UART',
        uart_port: 'Port', baud_rate: 'Baud', data_bits: 'Data Bits',
        parity: 'Parity', stop_bits: 'Stop Bits', flow_control: 'Flow Ctrl',
        action: 'Action', save_config: 'Save',

        // System Page
        title_system: 'System',
        product_info: 'Product', serial_number: 'SN', hw_version: 'HW Ver',
        // Hostname
        hostname: 'Host', save_hostname: 'Save',
        // Time
        time_settings: 'Time', ntp_server: 'NTP Server', ntp_status: 'NTP Status',
        save_btn: 'Save', sync_btn: 'NTP Sync', opt_sync_browser: 'Sync Browser Time',
        // Actions
        system_actions: 'Actions', reboot_btn: 'Reboot', reset_btn: 'Reset',
        confirm_reboot: 'Reboot?', confirm_reset: 'Reset all?', rebooting: 'Rebooting...',

        // Cron Page
        cron_title: 'Scheduled Tasks', cron_add: 'Add Job', cron_type: 'Type', cron_time: 'Time',
        cron_action: 'Action', cron_op: 'Op',
        cron_once: 'Once', cron_daily: 'Daily', cron_weekly: 'Weekly', cron_monthly: 'Monthly',
        cron_hourly: 'Hourly', cron_minutely: 'Minutely',
        cron_reboot: 'Reboot', cron_net: 'Net Restart', cron_ntp: 'NTP Sync',
        cron_del: 'Del', cron_save: 'Save', cron_enabled: 'Enabled', cron_empty: 'No Jobs',
        wday: 'WDay', mday: 'Day',

        // Modal & Messages
        save_success: 'Saved Successfully', reboot_now: 'Reboot Now', continue_config: 'Continue',
        save: 'Save', optional: 'Optional'
    }
};

var currentLang = localStorage.getItem('lang') || 'zh';

function setLang(l) {
    currentLang = l;
    localStorage.setItem('lang', l);
    applyLang();
}

function applyLang() {
    var dict = i18n[currentLang] || {};
    document.querySelectorAll('[data-i18n]').forEach(function (e) {
        var k = e.getAttribute('data-i18n');
        e.textContent = dict[k] || k;
    });
    document.querySelectorAll('[data-i18n-placeholder]').forEach(function (e) {
        var k = e.getAttribute('data-i18n-placeholder');
        e.placeholder = dict[k] || k;
    });
    var zh = document.getElementById('radio_zh'),
        en = document.getElementById('radio_en');
    if (zh) zh.checked = (currentLang === 'zh');
    if (en) en.checked = (currentLang === 'en');
}

function t(k) {
    return i18n[currentLang][k] || k;
}

/* Modal Logic */
function createModal() {
    if (document.getElementById('modal-overlay')) return;
    var div = document.createElement('div');
    div.id = 'modal-overlay';
    div.className = 'modal-overlay';
    div.innerHTML =
        "<div class='modal-box'>" +
        "  <div class='modal-title' id='modal-msg'></div>" +
        "  <div class='modal-buttons'>" +
        "    <button class='btn-primary' onclick='doRebootGlobal()'>" +
        "       <span data-i18n='reboot_now'></span>" + // Using dynamic update for innerHTML injection
        "    </button>" +
        "    <button class='btn-secondary' onclick='hideModal()'>" +
        "       <span data-i18n='continue_config'></span>" +
        "    </button>" +
        "  </div>" +
        "</div>";
    document.body.appendChild(div);
}

function showModal(msg) {
    createModal();
    var modal = document.getElementById('modal-overlay');
    document.getElementById('modal-msg').innerText = msg || t('save_success');
    var btn1 = modal.querySelector(".btn-primary");
    var btn2 = modal.querySelector(".btn-secondary");

    // Default show buttons
    if (btn1) btn1.style.display = 'inline-block';
    if (btn2) btn2.style.display = 'inline-block';

    modal.style.display = 'flex';
}

function showModalEx(msg, showReboot, showContinue) {
    createModal();
    // Re-apply lang for the dynamic modal content
    var tObj = i18n[currentLang];
    var modal = document.getElementById('modal-overlay');

    var btn1 = modal.querySelector(".btn-primary");
    var btn2 = modal.querySelector(".btn-secondary");
    if (btn1) btn1.innerText = t('reboot_now');
    if (btn2) btn2.innerText = t('continue_config');

    if (btn1) btn1.style.display = showReboot ? 'inline-block' : 'none';
    if (btn2) btn2.style.display = showContinue ? 'inline-block' : 'none';

    document.getElementById('modal-msg').innerText = msg;
    modal.style.display = 'flex';
}

function showLoading(msg) {
    showModalEx(msg, false, false);
}

function hideModal() {
    var modal = document.getElementById('modal-overlay');
    if (modal) modal.style.display = 'none';
}

/* Sidebar Rendering */
function renderSidebar() {
    var path = window.location.pathname;
    if (path === '/') path = '/index.html';

    var menu = [
        { id: 'm_st', href: '/index.html', i18n: 'menu_status' },
        { id: 'm_net', href: '/network.html', i18n: 'menu_network' },
        { id: 'm_vpn', href: '/wireguard.html', i18n: 'menu_vpn' },
        { id: 'm_mqtt', href: '/mqtt.html', i18n: 'menu_mqtt' },
        { id: 'm_ser', href: '/config.html', i18n: 'menu_serial' },
        { id: 'm_sys', href: '/system.html', i18n: 'menu_system' },
        { id: 'm_cron', href: '/cron.html', i18n: 'menu_cron' },
        { id: 'm_gps', href: '/gps.html', i18n: 'menu_gps' },
        { id: 'm_term', href: '/terminal.html', i18n: 'menu_terminal', target: '_blank' },
        { id: 'm_out', href: '/api/logout', i18n: 'menu_logout' }
    ];

    var sb = document.querySelector('.sidebar');
    if (!sb) return;

    sb.innerHTML = '';
    menu.forEach(function (item) {
        var a = document.createElement('a');
        a.id = item.id;
        a.href = item.href;
        a.setAttribute('data-i18n', item.i18n);
        if (item.target) a.target = item.target;
        // Simple active check
        if (path.indexOf(item.href) !== -1) {
            a.className = 'act';
        }
        sb.appendChild(a);

        // Initial visibility check
        if (item.id === 'm_gps') {
            a.style.display = localStorage.getItem('feat_gps') ? 'block' : 'none';
        } else if (item.id === 'm_vpn') {
            a.style.display = localStorage.getItem('feat_vpn') ? 'block' : 'none';
        } else if (item.id === 'm_mqtt') {
            a.style.display = localStorage.getItem('feat_mqtt') ? 'block' : 'none';
        } else if (item.id === 'm_cron') {
            a.style.display = localStorage.getItem('feat_cron') ? 'block' : 'none';
        }
    });
}

// Call renderSidebar on load
document.addEventListener('DOMContentLoaded', function () {
    renderSidebar();
    applyLang();
});

function checkFeatures(d) {
    var isStatusPayload = (d.type === 'status' || d.type === 'sys_info');
    if (d.feat_gps) {
        localStorage.setItem('feat_gps', 1);
    } else if (isStatusPayload) {
        // If status specifically lacks feat_gps, disable it
        localStorage.removeItem('feat_gps');
    }
    if (d.feat_vpn) {
        localStorage.setItem('feat_vpn', 1);
    } else if (isStatusPayload) {
        localStorage.removeItem('feat_vpn');
    }
    if (d.feat_mqtt) {
        localStorage.setItem('feat_mqtt', 1);
    } else if (isStatusPayload) {
        localStorage.removeItem('feat_mqtt');
    }
    if (d.feat_cron) {
        localStorage.setItem('feat_cron', 1);
    } else if (isStatusPayload) {
        localStorage.removeItem('feat_cron');
    }
    if (d.feat_dhcps) {
        localStorage.setItem('feat_dhcps', 1);
    } else if (isStatusPayload) {
        localStorage.removeItem('feat_dhcps');
    }

    var gps = document.getElementById('m_gps');
    if (gps) {
        gps.style.display = localStorage.getItem('feat_gps') ? 'block' : 'none';
    }
    var vpn = document.getElementById('m_vpn');
    if (vpn) {
        vpn.style.display = localStorage.getItem('feat_vpn') ? 'block' : 'none';
    }
    var mqtt = document.getElementById('m_mqtt');
    if (mqtt) {
        mqtt.style.display = localStorage.getItem('feat_mqtt') ? 'block' : 'none';
    }
    var cron = document.getElementById('m_cron');
    if (cron) {
        cron.style.display = localStorage.getItem('feat_cron') ? 'block' : 'none';
    }
}

function doRebootGlobal() {
    if (window.ws) {
        window.ws.send(JSON.stringify({
            cmd: 'reboot'
        }));
        alert(t('rebooting'));
    }
}
