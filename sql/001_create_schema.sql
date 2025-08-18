-- OSS/BSS System Database Schema
-- PostgreSQL 13+ required

-- Create extensions
CREATE EXTENSION IF NOT EXISTS "uuid-ossp";
CREATE EXTENSION IF NOT EXISTS "pg_stat_statements";
CREATE EXTENSION IF NOT EXISTS "pg_trgm";

-- Create schemas
CREATE SCHEMA IF NOT EXISTS oss_bss;
CREATE SCHEMA IF NOT EXISTS audit;
CREATE SCHEMA IF NOT EXISTS monitoring;

-- Set default schema
SET search_path TO oss_bss, public;

-- Create custom types
CREATE TYPE customer_status AS ENUM ('ACTIVE', 'SUSPENDED', 'TERMINATED', 'PENDING_ACTIVATION');
CREATE TYPE service_type AS ENUM ('VOICE', 'DATA', 'SMS', 'MMS');
CREATE TYPE session_status AS ENUM ('STARTED', 'ACTIVE', 'TERMINATED', 'FAILED');
CREATE TYPE protocol_type AS ENUM ('RADIUS', 'DIAMETER');
CREATE TYPE rating_type AS ENUM ('FLAT_RATE', 'TIERED', 'VOLUME_BASED', 'TIME_BASED', 'ZONE_BASED');
CREATE TYPE charging_model AS ENUM ('PREPAID', 'POSTPAID', 'HYBRID');

-- Subscription plans table
CREATE TABLE subscription_plans (
    plan_id UUID PRIMARY KEY DEFAULT uuid_generate_v4(),
    name VARCHAR(255) NOT NULL,
    description TEXT,
    monthly_fee DECIMAL(10,4) NOT NULL DEFAULT 0.0,
    is_unlimited BOOLEAN NOT NULL DEFAULT FALSE,
    service_rates JSONB NOT NULL DEFAULT '{}',
    included_units JSONB NOT NULL DEFAULT '{}',
    is_active BOOLEAN NOT NULL DEFAULT TRUE,
    created_at TIMESTAMP WITH TIME ZONE NOT NULL DEFAULT CURRENT_TIMESTAMP,
    updated_at TIMESTAMP WITH TIME ZONE NOT NULL DEFAULT CURRENT_TIMESTAMP
);

CREATE INDEX idx_subscription_plans_active ON subscription_plans(is_active);
CREATE INDEX idx_subscription_plans_name ON subscription_plans USING GIN (name gin_trgm_ops);

-- Customers table
CREATE TABLE customers (
    customer_id UUID PRIMARY KEY DEFAULT uuid_generate_v4(),
    msisdn VARCHAR(20) NOT NULL UNIQUE,
    imsi VARCHAR(20) NOT NULL UNIQUE,
    name VARCHAR(255) NOT NULL,
    email VARCHAR(255),
    status customer_status NOT NULL DEFAULT 'PENDING_ACTIVATION',
    current_plan_id UUID REFERENCES subscription_plans(plan_id),
    account_balance DECIMAL(12,4) NOT NULL DEFAULT 0.0,
    credit_limit DECIMAL(12,4) NOT NULL DEFAULT 0.0,
    created_at TIMESTAMP WITH TIME ZONE NOT NULL DEFAULT CURRENT_TIMESTAMP,
    last_modified TIMESTAMP WITH TIME ZONE NOT NULL DEFAULT CURRENT_TIMESTAMP
);

CREATE INDEX idx_customers_msisdn ON customers(msisdn);
CREATE INDEX idx_customers_imsi ON customers(imsi);
CREATE INDEX idx_customers_status ON customers(status);
CREATE INDEX idx_customers_plan ON customers(current_plan_id);
CREATE INDEX idx_customers_email ON customers USING GIN (email gin_trgm_ops);
CREATE INDEX idx_customers_name ON customers USING GIN (name gin_trgm_ops);

-- Rating rules table
CREATE TABLE rating_rules (
    rule_id UUID PRIMARY KEY DEFAULT uuid_generate_v4(),
    name VARCHAR(255) NOT NULL,
    description TEXT,
    rating_type rating_type NOT NULL,
    charging_model charging_model NOT NULL,
    service_type service_type NOT NULL,
    conditions JSONB NOT NULL DEFAULT '[]',
    tiers JSONB NOT NULL DEFAULT '[]',
    base_rate DECIMAL(10,6) NOT NULL DEFAULT 0.0,
    setup_fee DECIMAL(10,4) NOT NULL DEFAULT 0.0,
    minimum_charge DECIMAL(10,4) NOT NULL DEFAULT 0.0,
    is_active BOOLEAN NOT NULL DEFAULT TRUE,
    priority INTEGER NOT NULL DEFAULT 0,
    effective_from TIMESTAMP WITH TIME ZONE,
    effective_to TIMESTAMP WITH TIME ZONE,
    created_at TIMESTAMP WITH TIME ZONE NOT NULL DEFAULT CURRENT_TIMESTAMP,
    updated_at TIMESTAMP WITH TIME ZONE NOT NULL DEFAULT CURRENT_TIMESTAMP
);

CREATE INDEX idx_rating_rules_active ON rating_rules(is_active);
CREATE INDEX idx_rating_rules_service_type ON rating_rules(service_type);
CREATE INDEX idx_rating_rules_priority ON rating_rules(priority DESC);
CREATE INDEX idx_rating_rules_effective ON rating_rules(effective_from, effective_to);
CREATE INDEX idx_rating_rules_conditions ON rating_rules USING GIN (conditions);

-- Sessions table
CREATE TABLE sessions (
    session_id UUID PRIMARY KEY DEFAULT uuid_generate_v4(),
    customer_id UUID NOT NULL REFERENCES customers(customer_id),
    msisdn VARCHAR(20) NOT NULL,
    imsi VARCHAR(20) NOT NULL,
    protocol_type protocol_type NOT NULL,
    status session_status NOT NULL DEFAULT 'STARTED',
    nas_ip_address INET,
    nas_port VARCHAR(50),
    calling_station_id VARCHAR(50),
    called_station_id VARCHAR(50),
    acct_session_id VARCHAR(100),
    framed_ip_address INET,
    vendor_specific_attributes JSONB DEFAULT '{}',
    start_time TIMESTAMP WITH TIME ZONE NOT NULL DEFAULT CURRENT_TIMESTAMP,
    end_time TIMESTAMP WITH TIME ZONE,
    bytes_uploaded BIGINT NOT NULL DEFAULT 0,
    bytes_downloaded BIGINT NOT NULL DEFAULT 0,
    duration_seconds INTEGER NOT NULL DEFAULT 0,
    session_cost DECIMAL(10,4) NOT NULL DEFAULT 0.0,
    is_rated BOOLEAN NOT NULL DEFAULT FALSE,
    rating_rule_id UUID REFERENCES rating_rules(rule_id),
    created_at TIMESTAMP WITH TIME ZONE NOT NULL DEFAULT CURRENT_TIMESTAMP,
    updated_at TIMESTAMP WITH TIME ZONE NOT NULL DEFAULT CURRENT_TIMESTAMP
);

CREATE INDEX idx_sessions_customer ON sessions(customer_id);
CREATE INDEX idx_sessions_msisdn ON sessions(msisdn);
CREATE INDEX idx_sessions_status ON sessions(status);
CREATE INDEX idx_sessions_rated ON sessions(is_rated);
CREATE INDEX idx_sessions_time ON sessions(start_time);
CREATE INDEX idx_sessions_protocol ON sessions(protocol_type);
CREATE INDEX idx_sessions_nas_ip ON sessions(nas_ip_address);
CREATE INDEX idx_sessions_acct_session ON sessions(acct_session_id);

-- Service usage history
CREATE TABLE service_usage (
    usage_id UUID PRIMARY KEY DEFAULT uuid_generate_v4(),
    customer_id UUID NOT NULL REFERENCES customers(customer_id),
    session_id UUID REFERENCES sessions(session_id),
    service_type service_type NOT NULL,
    units_used BIGINT NOT NULL,
    cost DECIMAL(10,4) NOT NULL,
    usage_time TIMESTAMP WITH TIME ZONE NOT NULL DEFAULT CURRENT_TIMESTAMP,
    rating_rule_id UUID REFERENCES rating_rules(rule_id),
    billing_cycle_id UUID,
    created_at TIMESTAMP WITH TIME ZONE NOT NULL DEFAULT CURRENT_TIMESTAMP
);

CREATE INDEX idx_service_usage_customer ON service_usage(customer_id);
CREATE INDEX idx_service_usage_session ON service_usage(session_id);
CREATE INDEX idx_service_usage_time ON service_usage(usage_time);
CREATE INDEX idx_service_usage_type ON service_usage(service_type);
CREATE INDEX idx_service_usage_billing_cycle ON service_usage(billing_cycle_id);

-- Billing records
CREATE TABLE billing_records (
    record_id UUID PRIMARY KEY DEFAULT uuid_generate_v4(),
    customer_id UUID NOT NULL REFERENCES customers(customer_id),
    description TEXT NOT NULL,
    amount DECIMAL(10,4) NOT NULL,
    billing_date TIMESTAMP WITH TIME ZONE NOT NULL DEFAULT CURRENT_TIMESTAMP,
    session_id UUID REFERENCES sessions(session_id),
    rating_rule_id UUID REFERENCES rating_rules(rule_id),
    invoice_id UUID,
    is_processed BOOLEAN NOT NULL DEFAULT FALSE,
    created_at TIMESTAMP WITH TIME ZONE NOT NULL DEFAULT CURRENT_TIMESTAMP
);

CREATE INDEX idx_billing_records_customer ON billing_records(customer_id);
CREATE INDEX idx_billing_records_date ON billing_records(billing_date);
CREATE INDEX idx_billing_records_processed ON billing_records(is_processed);
CREATE INDEX idx_billing_records_invoice ON billing_records(invoice_id);

-- Invoices
CREATE TABLE invoices (
    invoice_id UUID PRIMARY KEY DEFAULT uuid_generate_v4(),
    customer_id UUID NOT NULL REFERENCES customers(customer_id),
    invoice_number VARCHAR(50) UNIQUE NOT NULL,
    invoice_date TIMESTAMP WITH TIME ZONE NOT NULL DEFAULT CURRENT_TIMESTAMP,
    due_date TIMESTAMP WITH TIME ZONE NOT NULL,
    subtotal DECIMAL(12,4) NOT NULL DEFAULT 0.0,
    tax_amount DECIMAL(12,4) NOT NULL DEFAULT 0.0,
    total_amount DECIMAL(12,4) NOT NULL DEFAULT 0.0,
    is_paid BOOLEAN NOT NULL DEFAULT FALSE,
    paid_date TIMESTAMP WITH TIME ZONE,
    payment_method VARCHAR(100),
    created_at TIMESTAMP WITH TIME ZONE NOT NULL DEFAULT CURRENT_TIMESTAMP
);

CREATE INDEX idx_invoices_customer ON invoices(customer_id);
CREATE INDEX idx_invoices_date ON invoices(invoice_date);
CREATE INDEX idx_invoices_due ON invoices(due_date);
CREATE INDEX idx_invoices_paid ON invoices(is_paid);
CREATE INDEX idx_invoices_number ON invoices(invoice_number);

-- Invoice items
CREATE TABLE invoice_items (
    item_id UUID PRIMARY KEY DEFAULT uuid_generate_v4(),
    invoice_id UUID NOT NULL REFERENCES invoices(invoice_id) ON DELETE CASCADE,
    description TEXT NOT NULL,
    quantity BIGINT NOT NULL DEFAULT 1,
    unit_price DECIMAL(10,6) NOT NULL,
    amount DECIMAL(10,4) NOT NULL,
    category VARCHAR(100),
    service_type service_type,
    usage_period_start TIMESTAMP WITH TIME ZONE,
    usage_period_end TIMESTAMP WITH TIME ZONE,
    created_at TIMESTAMP WITH TIME ZONE NOT NULL DEFAULT CURRENT_TIMESTAMP
);

CREATE INDEX idx_invoice_items_invoice ON invoice_items(invoice_id);
CREATE INDEX idx_invoice_items_category ON invoice_items(category);
CREATE INDEX idx_invoice_items_service_type ON invoice_items(service_type);

-- Payments
CREATE TABLE payments (
    payment_id UUID PRIMARY KEY DEFAULT uuid_generate_v4(),
    customer_id UUID NOT NULL REFERENCES customers(customer_id),
    invoice_id UUID REFERENCES invoices(invoice_id),
    amount DECIMAL(10,4) NOT NULL,
    payment_method VARCHAR(100) NOT NULL,
    payment_date TIMESTAMP WITH TIME ZONE NOT NULL DEFAULT CURRENT_TIMESTAMP,
    transaction_id VARCHAR(255),
    status VARCHAR(50) NOT NULL DEFAULT 'COMPLETED',
    notes TEXT,
    created_at TIMESTAMP WITH TIME ZONE NOT NULL DEFAULT CURRENT_TIMESTAMP
);

CREATE INDEX idx_payments_customer ON payments(customer_id);
CREATE INDEX idx_payments_invoice ON payments(invoice_id);
CREATE INDEX idx_payments_date ON payments(payment_date);
CREATE INDEX idx_payments_status ON payments(status);
CREATE INDEX idx_payments_transaction ON payments(transaction_id);

-- Create audit schema tables
CREATE TABLE audit.audit_log (
    audit_id UUID PRIMARY KEY DEFAULT uuid_generate_v4(),
    table_name VARCHAR(100) NOT NULL,
    operation VARCHAR(10) NOT NULL,
    old_values JSONB,
    new_values JSONB,
    user_id VARCHAR(100),
    timestamp TIMESTAMP WITH TIME ZONE NOT NULL DEFAULT CURRENT_TIMESTAMP
);

CREATE INDEX idx_audit_log_table ON audit.audit_log(table_name);
CREATE INDEX idx_audit_log_timestamp ON audit.audit_log(timestamp);
CREATE INDEX idx_audit_log_operation ON audit.audit_log(operation);

-- Create monitoring tables
CREATE TABLE monitoring.performance_metrics (
    metric_id UUID PRIMARY KEY DEFAULT uuid_generate_v4(),
    service_name VARCHAR(100) NOT NULL,
    metric_name VARCHAR(100) NOT NULL,
    metric_value DECIMAL(15,6) NOT NULL,
    tags JSONB DEFAULT '{}',
    timestamp TIMESTAMP WITH TIME ZONE NOT NULL DEFAULT CURRENT_TIMESTAMP
);

CREATE INDEX idx_metrics_service ON monitoring.performance_metrics(service_name);
CREATE INDEX idx_metrics_name ON monitoring.performance_metrics(metric_name);
CREATE INDEX idx_metrics_timestamp ON monitoring.performance_metrics(timestamp);

-- Create functions for automatic timestamp updates
CREATE OR REPLACE FUNCTION update_timestamp()
RETURNS TRIGGER AS $$
BEGIN
    NEW.updated_at = CURRENT_TIMESTAMP;
    RETURN NEW;
END;
$$ LANGUAGE plpgsql;

-- Create triggers for timestamp updates
CREATE TRIGGER trigger_customers_updated_at
    BEFORE UPDATE ON customers
    FOR EACH ROW EXECUTE FUNCTION update_timestamp();

CREATE TRIGGER trigger_subscription_plans_updated_at
    BEFORE UPDATE ON subscription_plans
    FOR EACH ROW EXECUTE FUNCTION update_timestamp();

CREATE TRIGGER trigger_rating_rules_updated_at
    BEFORE UPDATE ON rating_rules
    FOR EACH ROW EXECUTE FUNCTION update_timestamp();

CREATE TRIGGER trigger_sessions_updated_at
    BEFORE UPDATE ON sessions
    FOR EACH ROW EXECUTE FUNCTION update_timestamp();

-- Create audit trigger function
CREATE OR REPLACE FUNCTION audit_trigger_function()
RETURNS TRIGGER AS $$
BEGIN
    IF TG_OP = 'DELETE' THEN
        INSERT INTO audit.audit_log (table_name, operation, old_values)
        VALUES (TG_TABLE_NAME, TG_OP, to_jsonb(OLD));
        RETURN OLD;
    ELSIF TG_OP = 'UPDATE' THEN
        INSERT INTO audit.audit_log (table_name, operation, old_values, new_values)
        VALUES (TG_TABLE_NAME, TG_OP, to_jsonb(OLD), to_jsonb(NEW));
        RETURN NEW;
    ELSIF TG_OP = 'INSERT' THEN
        INSERT INTO audit.audit_log (table_name, operation, new_values)
        VALUES (TG_TABLE_NAME, TG_OP, to_jsonb(NEW));
        RETURN NEW;
    END IF;
    RETURN NULL;
END;
$$ LANGUAGE plpgsql;

-- Create audit triggers
CREATE TRIGGER audit_customers AFTER INSERT OR UPDATE OR DELETE ON customers
    FOR EACH ROW EXECUTE FUNCTION audit_trigger_function();

CREATE TRIGGER audit_sessions AFTER INSERT OR UPDATE OR DELETE ON sessions
    FOR EACH ROW EXECUTE FUNCTION audit_trigger_function();

CREATE TRIGGER audit_billing_records AFTER INSERT OR UPDATE OR DELETE ON billing_records
    FOR EACH ROW EXECUTE FUNCTION audit_trigger_function();

-- Create materialized views for reporting
CREATE MATERIALIZED VIEW customer_monthly_usage AS
SELECT 
    c.customer_id,
    c.msisdn,
    c.name,
    DATE_TRUNC('month', su.usage_time) AS usage_month,
    su.service_type,
    SUM(su.units_used) AS total_units,
    SUM(su.cost) AS total_cost,
    COUNT(*) AS usage_count
FROM customers c
JOIN service_usage su ON c.customer_id = su.customer_id
GROUP BY c.customer_id, c.msisdn, c.name, DATE_TRUNC('month', su.usage_time), su.service_type;

CREATE UNIQUE INDEX idx_customer_monthly_usage_unique 
ON customer_monthly_usage(customer_id, usage_month, service_type);

-- Revenue by service type view
CREATE MATERIALIZED VIEW revenue_by_service AS
SELECT 
    DATE_TRUNC('day', billing_date) AS billing_day,
    service_type,
    SUM(amount) AS total_revenue,
    COUNT(*) AS transaction_count,
    AVG(amount) AS avg_transaction_amount
FROM billing_records br
JOIN service_usage su ON br.session_id = su.session_id
GROUP BY DATE_TRUNC('day', billing_date), service_type;

CREATE UNIQUE INDEX idx_revenue_by_service_unique 
ON revenue_by_service(billing_day, service_type);

-- Create partitioned tables for high-volume data
-- Sessions partitioned by month
CREATE TABLE sessions_y2024m01 PARTITION OF sessions
FOR VALUES FROM ('2024-01-01') TO ('2024-02-01');

CREATE TABLE sessions_y2024m02 PARTITION OF sessions
FOR VALUES FROM ('2024-02-01') TO ('2024-03-01');

-- Service usage partitioned by month
CREATE TABLE service_usage_y2024m01 PARTITION OF service_usage
FOR VALUES FROM ('2024-01-01') TO ('2024-02-01');

CREATE TABLE service_usage_y2024m02 PARTITION OF service_usage
FOR VALUES FROM ('2024-02-01') TO ('2024-03-01');

-- Grant permissions
GRANT USAGE ON SCHEMA oss_bss TO app_user;
GRANT SELECT, INSERT, UPDATE, DELETE ON ALL TABLES IN SCHEMA oss_bss TO app_user;
GRANT USAGE, SELECT ON ALL SEQUENCES IN SCHEMA oss_bss TO app_user;

GRANT SELECT ON ALL TABLES IN SCHEMA audit TO app_user;
GRANT INSERT ON monitoring.performance_metrics TO app_user;
